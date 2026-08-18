#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace cue::dsp
{
    struct MasterMeters
    {
        float peakL = 0.0f, peakR = 0.0f;        // linear peak since last read
        float lufsM = -100.0f;                   // momentary (400 ms)
        float lufsS = -100.0f;                   // short-term (3 s)
        float lufsI = -100.0f;                   // integrated (gated, since reset)
        float correlation = 1.0f;                // -1..+1
    };

    // ========================================================================
    // MeterProbe — mastering meter measurement on the audio thread, polled
    // from the UI. Implements ITU-R BS.1770 loudness:
    //   - K-weighting (high shelf +4 dB @ ~1.68 kHz, high-pass @ ~38 Hz),
    //     designed at the running sample rate
    //   - momentary = 400 ms window, short-term = 3 s (10 ms energy chunks)
    //   - integrated with the -70 LUFS absolute gate and -10 LU relative
    //     gate, computed from a bounded loudness histogram (O(1) memory)
    // Plus true channel peaks (max-hold until read) and stereo correlation.
    // ========================================================================
    class MeterProbe
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            designKWeighting();

            chunkLen = juce::jmax (1, (int) std::round (sr * 0.010));   // 10 ms
            energyRing.assign (300, 0.0);                                // 3 s
            ringPos = 0;
            ringFilled = 0;
            chunkAcc = 0.0;
            chunkCount = 0;

            histogram.assign (kHistBins, 0.0);
            histEnergy.assign (kHistBins, 0.0);
            blockAcc = 0.0;
            blockCount = 0;
            integrated.store (-100.0f);
            resetRequest.store (false);

            for (auto& f : shelf) f.reset();
            for (auto& f : highPass) f.reset();

            peakL.store (0.0f);
            peakR.store (0.0f);
        }

        void resetIntegrated()                     // safe from any thread
        {
            resetRequest.store (true);
        }

        //==================================================================
        void process (const juce::AudioBuffer<float>& buffer)
        {
            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());

            auto* l = buffer.getReadPointer (0);
            auto* r = nCh > 1 ? buffer.getReadPointer (1) : l;

            float pkL = peakL.load(), pkR = peakR.load();
            double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0;

            for (int i = 0; i < n; ++i)
            {
                pkL = juce::jmax (pkL, std::abs (l[i]));
                pkR = juce::jmax (pkR, std::abs (r[i]));

                sumLR += (double) l[i] * r[i];
                sumLL += (double) l[i] * l[i];
                sumRR += (double) r[i] * r[i];

                // K-weighted energy (both channels, weight 1.0 each)
                const auto kl = highPass[0].process (shelf[0].process (l[i]));
                const auto kr = highPass[1].process (shelf[1].process (r[i]));
                chunkAcc += (double) kl * kl + (double) kr * kr;

                if (++chunkCount >= chunkLen)
                {
                    const auto meanSq = chunkAcc / (double) chunkLen;
                    energyRing[(size_t) ringPos] = meanSq;
                    ringPos = (ringPos + 1) % (int) energyRing.size();
                    ringFilled = juce::jmin ((int) energyRing.size(), ringFilled + 1);
                    chunkAcc = 0.0;
                    chunkCount = 0;

                    accumulateIntegrated (meanSq);
                }
            }

            peakL.store (pkL);
            peakR.store (pkR);

            const auto denom = std::sqrt (sumLL * sumRR);
            if (denom > 1.0e-12)
                corrSmooth.store (0.85f * corrSmooth.load() + 0.15f * (float) (sumLR / denom));

            momentary.store ((float) windowLufs (40));    // 400 ms
            shortTerm.store ((float) windowLufs (300));   // 3 s
        }

        //==================================================================
        MasterMeters read()                        // UI thread; peaks reset on read
        {
            MasterMeters m;
            m.peakL = peakL.exchange (0.0f);
            m.peakR = peakR.exchange (0.0f);
            m.lufsM = momentary.load();
            m.lufsS = shortTerm.load();
            m.lufsI = integrated.load();
            m.correlation = corrSmooth.load();
            return m;
        }

    private:
        //==================================================================
        struct Biquad
        {
            void set (double b0_, double b1_, double b2_, double a1_, double a2_)
            {
                b0 = b0_; b1 = b1_; b2 = b2_; a1 = a1_; a2 = a2_;
            }
            void reset() { z1 = z2 = 0.0; }
            float process (float x) noexcept
            {
                const auto y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return (float) y;
            }
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        };

        // BS.1770 K-weighting designed at the running sample rate
        // (parameterisation after Brecht De Man's derivation)
        void designKWeighting()
        {
            {   // stage 1: high shelf, f0 ~1681.97 Hz, +3.99984 dB, Q 0.70717
                const auto f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const auto K  = std::tan (juce::MathConstants<double>::pi * f0 / sr);
                const auto Vh = std::pow (10.0, G / 20.0);
                const auto Vb = std::pow (Vh, 0.4996667741545416);
                const auto d  = 1.0 + K / Q + K * K;
                shelfCoef ((Vh + Vb * K / Q + K * K) / d,
                           2.0 * (K * K - Vh) / d,
                           (Vh - Vb * K / Q + K * K) / d,
                           2.0 * (K * K - 1.0) / d,
                           (1.0 - K / Q + K * K) / d);
            }
            {   // stage 2: high-pass, f0 ~38.135 Hz, Q 0.50033
                const auto f0 = 38.13547087602444, Q = 0.5003270373238773;
                const auto K  = std::tan (juce::MathConstants<double>::pi * f0 / sr);
                const auto d  = 1.0 + K / Q + K * K;
                hpCoef (1.0 / d, -2.0 / d, 1.0 / d,
                        2.0 * (K * K - 1.0) / d,
                        (1.0 - K / Q + K * K) / d);
            }
        }

        void shelfCoef (double b0, double b1, double b2, double a1, double a2)
        {
            for (auto& f : shelf) f.set (b0, b1, b2, a1, a2);
        }
        void hpCoef (double b0, double b1, double b2, double a1, double a2)
        {
            for (auto& f : highPass) f.set (b0, b1, b2, a1, a2);
        }

        //==================================================================
        double windowLufs (int chunks) const
        {
            const auto avail = juce::jmin (chunks, ringFilled);
            if (avail <= 0)
                return -100.0;

            double acc = 0.0;
            for (int i = 0; i < avail; ++i)
                acc += energyRing[(size_t) ((ringPos - 1 - i + (int) energyRing.size() * 2) % (int) energyRing.size())];

            return lufsFromMeanSquare (acc / (double) avail);
        }

        static double lufsFromMeanSquare (double ms)
        {
            return ms > 1.0e-12 ? -0.691 + 10.0 * std::log10 (ms) : -100.0;
        }

        // integrated: 400 ms blocks (non-overlapping approximation) into a
        // loudness histogram from -70..0 LUFS in 0.1 LU bins.
        // Runs on the audio thread only; the result is published atomically.
        void accumulateIntegrated (double chunkMeanSq)
        {
            if (resetRequest.exchange (false))
            {
                std::fill (histogram.begin(), histogram.end(), 0.0);
                std::fill (histEnergy.begin(), histEnergy.end(), 0.0);
                blockAcc = 0.0;
                blockCount = 0;
                integrated.store (-100.0f);
            }

            blockAcc += chunkMeanSq;
            if (++blockCount < 40)                     // 40 x 10 ms = 400 ms
                return;

            const auto meanSq = blockAcc / 40.0;
            blockAcc = 0.0;
            blockCount = 0;

            const auto lufs = lufsFromMeanSquare (meanSq);
            if (lufs >= -70.0)                          // absolute gate
            {
                const auto bin = juce::jlimit (0, kHistBins - 1, (int) ((lufs + 70.0) * 10.0));
                histogram[(size_t) bin] += 1.0;
                histEnergy[(size_t) bin] += meanSq;
                integrated.store (computeIntegrated());
            }
        }

        float computeIntegrated()
        {
            // pass 1: ungated (above absolute gate) mean
            double count = 0.0, energy = 0.0;
            for (int i = 0; i < kHistBins; ++i)
            {
                count += histogram[(size_t) i];
                energy += histEnergy[(size_t) i];
            }
            if (count < 1.0)
                return -100.0f;

            const auto relGate = lufsFromMeanSquare (energy / count) - 10.0;   // relative gate

            // pass 2: mean of blocks above the relative gate
            double gCount = 0.0, gEnergy = 0.0;
            const auto firstBin = juce::jlimit (0, kHistBins - 1, (int) ((relGate + 70.0) * 10.0));
            for (int i = firstBin; i < kHistBins; ++i)
            {
                gCount += histogram[(size_t) i];
                gEnergy += histEnergy[(size_t) i];
            }
            if (gCount < 1.0)
                return -100.0f;

            return (float) lufsFromMeanSquare (gEnergy / gCount);
        }

        //==================================================================
        static constexpr int kHistBins = 700;      // -70..0 LUFS, 0.1 LU bins

        double sr = 48000.0;
        std::array<Biquad, 2> shelf, highPass;

        std::vector<double> energyRing;
        int chunkLen = 480, chunkCount = 0, ringPos = 0, ringFilled = 0;
        double chunkAcc = 0.0;

        std::vector<double> histogram, histEnergy;
        double blockAcc = 0.0;
        int blockCount = 0;

        std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
        std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f };
        std::atomic<float> corrSmooth { 1.0f };
        std::atomic<float> integrated { -100.0f };
        std::atomic<bool> resetRequest { false };
    };
}
