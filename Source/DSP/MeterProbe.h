#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>

namespace cue::dsp
{
    struct MasterMeters
    {
        float peakL = 0.0f, peakR = 0.0f;        // linear peak since last read
        float lufsM = -100.0f;                   // momentary (400 ms)
        float lufsS = -100.0f;                   // short-term (3 s)
        float lufsI = -100.0f;                   // integrated (gated, since reset)
        float truePeakMaxDbtp = -100.0f;         // 4x oversampled max since reset
        float correlation = 1.0f;                // -1..+1
    };

    // ========================================================================
    // MeterProbe — mastering meter measurement on the audio thread, polled
    // from the UI. Implements ITU-R BS.1770 loudness:
    //   - K-weighting (high shelf +4 dB @ ~1.68 kHz, high-pass @ ~38 Hz),
    //     designed at the running sample rate
    //   - momentary = 400 ms window, short-term = 3 s (10 ms energy chunks)
    //   - integrated with 400 ms blocks, 100 ms hops, the -70 LUFS absolute
    //     gate and -10 LU relative gate (ITU-R BS.1770-5)
    // Plus 4x oversampled maximum true peak, sample peaks, and correlation.
    // All storage is allocated/prepared before process(); the audio-thread path
    // performs no allocation, locking, or blocking work.
    // ========================================================================
    class MeterProbe
    {
    public:
        void prepare (double sampleRate, int maximumBlockSize, int numChannels)
        {
            sr = sampleRate;
            designKWeighting();

            chunkLen = juce::jmax (1, (int) std::round (sr * 0.010));   // 10 ms
            preparedChannels = juce::jlimit (1, 2, numChannels);

            truePeakOversampling = std::make_unique<juce::dsp::Oversampling<float>> (
                (size_t) preparedChannels,
                2, // 2^2 = 4x, sufficient for 44.1/48 kHz programme material
                juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                true,
                false);
            truePeakOversampling->initProcessing ((size_t) juce::jmax (1, maximumBlockSize));

            resetMeasurementState();
            resetRequest.store (false, std::memory_order_relaxed);
        }

        void requestMeasurementReset()             // safe from any thread
        {
            resetRequest.store (true, std::memory_order_release);
        }

        //==================================================================
        void process (const juce::AudioBuffer<float>& buffer)
        {
            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());
            if (n <= 0 || nCh <= 0)
                return;

            if (resetRequest.exchange (false, std::memory_order_acq_rel))
                resetMeasurementState();

            auto* l = buffer.getReadPointer (0);
            auto* r = nCh > 1 ? buffer.getReadPointer (1) : l;

            float pkL = peakL.load (std::memory_order_relaxed);
            float pkR = peakR.load (std::memory_order_relaxed);
            double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0;

            for (int i = 0; i < n; ++i)
            {
                pkL = juce::jmax (pkL, std::abs (l[i]));
                pkR = juce::jmax (pkR, std::abs (r[i]));

                sumLR += (double) l[i] * r[i];
                sumLL += (double) l[i] * l[i];
                sumRR += (double) r[i] * r[i];

                // K-weighted channel sum. A mono programme is one channel, not
                // duplicated stereo; duplicating it would read about +3.01 LU.
                const auto kl = highPass[0].process (shelf[0].process (l[i]));
                chunkAcc += (double) kl * kl;
                if (nCh > 1)
                {
                    const auto kr = highPass[1].process (shelf[1].process (r[i]));
                    chunkAcc += (double) kr * kr;
                }

                if (++chunkCount >= chunkLen)
                {
                    const auto meanSq = chunkAcc / (double) chunkLen;
                    energyRing[(size_t) ringPos] = meanSq;
                    ringPos = (ringPos + 1) % (int) energyRing.size();
                    ringFilled = juce::jmin ((int) energyRing.size(), ringFilled + 1);
                    chunkAcc = 0.0;
                    chunkCount = 0;

                    accumulateIntegrated();
                }
            }

            peakL.store (pkL, std::memory_order_relaxed);
            peakR.store (pkR, std::memory_order_relaxed);

            const auto denom = std::sqrt (sumLL * sumRR);
            if (denom > 1.0e-12)
                corrSmooth.store (0.85f * corrSmooth.load (std::memory_order_relaxed)
                                  + 0.15f * (float) (sumLR / denom),
                                  std::memory_order_relaxed);

            momentary.store ((float) windowLufs (40), std::memory_order_relaxed);    // 400 ms
            shortTerm.store ((float) windowLufs (300), std::memory_order_relaxed);   // 3 s

            measureTruePeak (buffer, nCh);
        }

        //==================================================================
        MasterMeters read()                        // UI thread; peaks reset on read
        {
            MasterMeters m;
            m.peakL = peakL.exchange (0.0f, std::memory_order_relaxed);
            m.peakR = peakR.exchange (0.0f, std::memory_order_relaxed);
            m.lufsM = momentary.load (std::memory_order_relaxed);
            m.lufsS = shortTerm.load (std::memory_order_relaxed);
            m.lufsI = integrated.load (std::memory_order_relaxed);
            m.truePeakMaxDbtp = gainToDb (truePeakMax.load (std::memory_order_relaxed));
            m.correlation = corrSmooth.load (std::memory_order_relaxed);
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

        double windowMeanSquare (int chunks) const
        {
            const auto avail = juce::jmin (chunks, ringFilled);
            if (avail <= 0)
                return 0.0;

            double acc = 0.0;
            for (int i = 0; i < avail; ++i)
                acc += energyRing[(size_t) ((ringPos - 1 - i + kEnergyChunks * 2) % kEnergyChunks)];

            return acc / (double) avail;
        }

        // Integrated loudness uses 400 ms blocks on a 100 ms hop (75% overlap)
        // and stores their exact energy in a bounded 0.1 LU histogram.
        // Runs on the audio thread only; the result is published atomically.
        void accumulateIntegrated()
        {
            ++chunksSinceReset;
            if (chunksSinceReset < kMomentaryChunks)
                return;

            if (++integratedHopChunks < kIntegratedHopChunks)
                return;
            integratedHopChunks = 0;

            const auto meanSq = windowMeanSquare (kMomentaryChunks);
            const auto lufs = lufsFromMeanSquare (meanSq);
            if (lufs >= -70.0)                          // absolute gate
            {
                const auto bin = juce::jlimit (0, kHistBins - 1, (int) ((lufs + 70.0) * 10.0));
                histogram[(size_t) bin] += 1.0;
                histEnergy[(size_t) bin] += meanSq;
                integrated.store (computeIntegrated(), std::memory_order_relaxed);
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

        void measureTruePeak (const juce::AudioBuffer<float>& buffer, int nCh) noexcept
        {
            if (truePeakOversampling == nullptr || nCh != preparedChannels)
                return;

            const juce::dsp::AudioBlock<const float> inputBlock (buffer);
            const auto upsampled = truePeakOversampling->processSamplesUp (inputBlock);
            float blockMax = 0.0f;
            for (int ch = 0; ch < nCh; ++ch)
            {
                const auto* samples = upsampled.getChannelPointer ((size_t) ch);
                for (size_t i = 0; i < upsampled.getNumSamples(); ++i)
                    blockMax = juce::jmax (blockMax, std::abs (samples[i]));
            }

            auto held = truePeakMax.load (std::memory_order_relaxed);
            while (blockMax > held
                   && ! truePeakMax.compare_exchange_weak (held, blockMax,
                                                            std::memory_order_relaxed,
                                                            std::memory_order_relaxed))
            {
            }
        }

        static float gainToDb (float gain) noexcept
        {
            return gain > 1.0e-5f ? 20.0f * std::log10 (gain) : -100.0f;
        }

        void resetMeasurementState() noexcept
        {
            energyRing.fill (0.0);
            histogram.fill (0.0);
            histEnergy.fill (0.0);
            ringPos = 0;
            ringFilled = 0;
            chunkAcc = 0.0;
            chunkCount = 0;
            chunksSinceReset = 0;
            // The first valid 400 ms block is published immediately; later
            // blocks follow on the required 100 ms hop.
            integratedHopChunks = kIntegratedHopChunks - 1;

            for (auto& f : shelf) f.reset();
            for (auto& f : highPass) f.reset();
            if (truePeakOversampling != nullptr)
                truePeakOversampling->reset();

            peakL.store (0.0f, std::memory_order_relaxed);
            peakR.store (0.0f, std::memory_order_relaxed);
            momentary.store (-100.0f, std::memory_order_relaxed);
            shortTerm.store (-100.0f, std::memory_order_relaxed);
            integrated.store (-100.0f, std::memory_order_relaxed);
            truePeakMax.store (0.0f, std::memory_order_relaxed);
            corrSmooth.store (1.0f, std::memory_order_relaxed);
        }

        //==================================================================
        static constexpr int kEnergyChunks = 300;          // 3 s at 10 ms
        static constexpr int kMomentaryChunks = 40;         // 400 ms
        static constexpr int kIntegratedHopChunks = 10;     // 100 ms
        static constexpr int kHistBins = 800;               // -70..+10 LUFS

        double sr = 48000.0;
        std::array<Biquad, 2> shelf, highPass;
        int preparedChannels = 2;
        std::unique_ptr<juce::dsp::Oversampling<float>> truePeakOversampling;

        std::array<double, kEnergyChunks> energyRing {};
        int chunkLen = 480, chunkCount = 0, ringPos = 0, ringFilled = 0;
        double chunkAcc = 0.0;

        std::array<double, kHistBins> histogram {}, histEnergy {};
        int chunksSinceReset = 0, integratedHopChunks = 0;

        std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
        std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f };
        std::atomic<float> corrSmooth { 1.0f };
        std::atomic<float> integrated { -100.0f };
        std::atomic<float> truePeakMax { 0.0f };
        std::atomic<bool> resetRequest { false };
    };
}
