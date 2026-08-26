// ============================================================================
// QualityTests — offline verification for the audio-quality properties of the
// colour, time and filter modules. DynamicsTests covers the compressor and the
// limiter's dynamics; this covers the things a listening test catches late:
// aliasing, sample-rate-dependent filters, interpolator loss, parallel-path
// alignment, and honest latency reporting.
//
// Not part of the plugin build. Built by the CMake option
// -DCUERACK_BUILD_DSP_TESTS=ON alongside the other harnesses.
// ============================================================================

#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
#include "DSP/IronStage.h"
#include "DSP/CueAmp.h"
#include "DSP/CueSaturation.h"
#include "DSP/CueDelay.h"
#include "DSP/CueHalftime.h"
#include "DSP/ApiEQ.h"
#include "DSP/ApiLimiter.h"
#include "DSP/CueCrusher.h"
#include "DSP/CueReverb.h"
#include "DSP/CueImager.h"
#include "DSP/CueModulation.h"

static int failures = 0;
static void check (bool ok, const char* name, double got, double want, double tol)
{
    std::printf ("%-56s %s  (got %9.4f, want %9.4f +/-%.3f)\n",
                 name, ok ? "PASS" : "FAIL", got, want, tol);
    if (! ok) ++failures;
}
static void note (const char* name, double got)
{
    std::printf ("%-56s        %9.4f\n", name, got);
}

// Steady-state magnitude response of a processor at a given frequency.
// Modules prepared with maximumBlockSize=512 size scratch to it; feed in
// chunks so the harness never asks for more than they were prepared for.
template <typename Fn>
static void runChunked (juce::AudioBuffer<float>& target, Fn&& run)
{
    for (int start = 0; start < target.getNumSamples(); start += 512)
    {
        const auto len = std::min (512, target.getNumSamples() - start);
        juce::AudioBuffer<float> view (target.getArrayOfWritePointers(),
                                       target.getNumChannels(), start, len);
        run (view);
    }
}

template <typename Fn>
static double magnitudeAt (double sr, double freq, double amp, Fn&& run, int blocks = 200, int block = 512)
{
    juce::AudioBuffer<float> buf (2, block);
    double phase = 0.0;
    const auto inc = juce::MathConstants<double>::twoPi * freq / sr;
    double peak = 0.0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto s = (float) (amp * std::sin (phase));
            phase += inc;
            buf.setSample (0, i, s);
            buf.setSample (1, i, s);
        }
        runChunked (buf, run);
        if (b >= blocks - 20)                      // settled
            for (int i = 0; i < block; ++i)
                peak = std::max (peak, (double) std::abs (buf.getSample (0, i)));
    }
    return peak / amp;
}

// Total energy that is NOT at the fundamental or its harmonics -> alias hash.
template <typename Fn>
static double aliasFloorDb (double sr, double freq, double amp, Fn&& run)
{
    const int fftOrder = 15, n = 1 << fftOrder;
    juce::dsp::FFT fft (fftOrder);
    juce::AudioBuffer<float> buf (2, n);
    double phase = 0.0;
    const auto inc = juce::MathConstants<double>::twoPi * freq / sr;
    // warm up
    for (int b = 0; b < 8; ++b)
    {
        for (int i = 0; i < n; ++i) { const auto s=(float)(amp*std::sin(phase)); phase+=inc; buf.setSample(0,i,s); buf.setSample(1,i,s); }
        runChunked (buf, run);
    }
    for (int i = 0; i < n; ++i) { const auto s=(float)(amp*std::sin(phase)); phase+=inc; buf.setSample(0,i,s); buf.setSample(1,i,s); }
    runChunked (buf, run);

    std::vector<float> fd ((size_t) n * 2, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (n - 1));
        fd[(size_t) i] = buf.getSample (0, i) * w;
    }
    fft.performFrequencyOnlyForwardTransform (fd.data());

    double fundamental = 0.0, alias = 0.0;
    const auto binHz = sr / n;
    for (int k = 1; k < n / 2; ++k)
    {
        const auto p = (double) fd[(size_t) k] * fd[(size_t) k];
        const auto f = k * binHz;
        // is this bin within 30 Hz of any harmonic of the fundamental?
        const auto nearest = std::round (f / freq);
        const auto isHarmonic = nearest >= 1.0 && std::abs (f - nearest * freq) < 40.0;
        if (isHarmonic) fundamental += p; else alias += p;
    }
    return 10.0 * std::log10 ((alias + 1e-30) / (fundamental + 1e-30));
}

int main()
{
    // ------------------------------------------------------------------
    // 1. Sample-rate-correct DC blockers
    // ------------------------------------------------------------------
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        juce::dsp::ProcessSpec spec { sr, 512, 2 };
        cue::dsp::IronStage iron;
        iron.prepare (spec);
        iron.setAmount (0.0f);                     // measure the linear path only
        const auto at40 = magnitudeAt (sr, 40.0, 0.02, [&] (auto& b) { iron.process (b); });
        const auto at400 = magnitudeAt (sr, 400.0, 0.02, [&] (auto& b) { iron.process (b); });
        char name[96];
        std::snprintf (name, sizeof name, "IronStage 40 Hz vs 400 Hz @ %.0f kHz (dB)", sr / 1000.0);
        check (std::abs (20.0 * std::log10 (at40 / at400)) < 0.6, name,
               20.0 * std::log10 (at40 / at400), 0.0, 0.6);
    }

    {
        juce::dsp::ProcessSpec spec { 96000.0, 512, 2 };
        cue::dsp::CueAmp amp;
        amp.prepare (spec);
        amp.setParams (0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        const auto at60 = magnitudeAt (96000.0, 60.0, 0.02, [&] (auto& b) { amp.process (b); });
        const auto at500 = magnitudeAt (96000.0, 500.0, 0.02, [&] (auto& b) { amp.process (b); });
        check (std::abs (20.0 * std::log10 (at60 / at500)) < 1.5,
               "CueAmp 60 Hz vs 500 Hz @ 96 kHz (dB)",
               20.0 * std::log10 (at60 / at500), 0.0, 1.5);
    }

    // ------------------------------------------------------------------
    // 2. Saturation aliasing
    // ------------------------------------------------------------------
    {
        juce::dsp::ProcessSpec spec { 44100.0, 512, 2 };
        for (int mode = 0; mode < 3; ++mode)
        {
            cue::dsp::CueSaturation sat;
            sat.prepare (spec);
            sat.setParams (18.0f, 0.0f, mode, 1.0f);
            const auto db = aliasFloorDb (44100.0, 3000.0, 0.5, [&] (auto& b) { sat.process (b); });
            char name[96];
            std::snprintf (name, sizeof name, "CueSaturation mode %d alias/signal @18 dB (dB)", mode);
            check (db < -65.0, name, db, -75.0, 15.0);
        }
    }

    // ------------------------------------------------------------------
    // 3. Limiter: latency accounting, bypass alignment, true peak
    // ------------------------------------------------------------------
    {
        juce::dsp::ProcessSpec spec { 48000.0, 512, 2 };
        cue::dsp::ApiLimiter lim;
        lim.prepare (spec);
        note ("ApiLimiter reported latency (samples)", lim.getLatencySamples());

        // processBypassed must delay by exactly the reported latency
        lim.reset();
        const int n = 4096;
        juce::AudioBuffer<float> buf (2, n);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        buf.setSample (1, 0, 1.0f);
        lim.processBypassed (buf);
        int pos = -1;
        for (int i = 0; i < n; ++i)
            if (std::abs (buf.getSample (0, i)) > 0.5f) { pos = i; break; }
        check (pos == lim.getLatencySamples(), "processBypassed delay == reported latency",
               pos, lim.getLatencySamples(), 0.0);
    }

    // true peak: a signal whose samples sit under the ceiling but whose
    // reconstruction overshoots badly (alternating +/- at fs/4 with an offset)
    {
        const double sr = 48000.0;
        juce::dsp::ProcessSpec spec { sr, 512, 2 };
        auto measureIsp = [&] (bool truePeak)
        {
            cue::dsp::ApiLimiter lim;
            lim.prepare (spec);
            lim.setParams (12.0f, -1.0f, 100.0f, true, truePeak);

            const int blocks = 60, block = 512;
            juce::AudioBuffer<float> buf (2, block);
            std::vector<float> captured;
            double phase = 0.0;
            const auto inc = juce::MathConstants<double>::twoPi * (sr * 0.24) / sr;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const auto s = (float) (0.9 * std::sin (phase) + 0.35 * std::sin (3.0 * phase));
                    phase += inc;
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                lim.process (buf);
                if (b >= 20)
                    for (int i = 0; i < block; ++i) captured.push_back (buf.getSample (0, i));
            }
            // measure the real inter-sample peak with 8x FIR oversampling
            juce::AudioBuffer<float> cap (1, (int) captured.size());
            std::copy (captured.begin(), captured.end(), cap.getWritePointer (0));
            juce::dsp::Oversampling<float> os (1, 3,
                juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
            os.initProcessing ((size_t) cap.getNumSamples());
            juce::dsp::AudioBlock<float> blk (cap);
            auto up = os.processSamplesUp (blk);
            float mx = 0.0f;
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                mx = std::max (mx, std::abs (up.getChannelPointer (0)[i]));
            return 20.0 * std::log10 (std::max (1e-9f, mx));
        };
        const auto offDbtp = measureIsp (false);
        const auto onDbtp  = measureIsp (true);
        note ("limiter output true peak, TRUE PEAK off (dBTP)", offDbtp);
        check (onDbtp <= -1.0 + 0.15, "limiter output true peak, TRUE PEAK on (dBTP)",
               onDbtp, -1.0, 0.15);
    }

    // ------------------------------------------------------------------
    // 4. EQ: flat at 0 dB, and the LF band actually delivers its boost
    // ------------------------------------------------------------------
    {
        const double sr = 44100.0;
        cue::dsp::ApiEQ eq;
        eq.prepare (sr, 2);
        cue::dsp::ApiEQ::Bands g {};
        eq.setParams (g, false, false);
        eq.setEnabled (true);
        const auto flat = magnitudeAt (sr, 1000.0, 0.25, [&] (auto& b) { eq.process (b); });
        check (std::abs (20.0 * std::log10 (flat)) < 0.05, "ApiEQ unity at 0 dB (dB)",
               20.0 * std::log10 (flat), 0.0, 0.05);

        cue::dsp::ApiEQ eq2;
        eq2.prepare (sr, 2);
        cue::dsp::ApiEQ::Bands g2 {};
        g2[0] = { 100.0f, 12.0f, 0.70f };
        eq2.setParams (g2, false, false);
        eq2.setEnabled (true);
        const auto boost = magnitudeAt (sr, 100.0, 0.05, [&] (auto& b) { eq2.process (b); }, 400);
        check (std::abs (20.0 * std::log10 (boost) - 12.0) < 0.35,
               "ApiEQ LF band +12 dB at 100 Hz (dB)", 20.0 * std::log10 (boost), 12.0, 0.35);

        // HF band switched to a shelf: an octave above an 8 kHz corner the
        // full +12 dB should be there.
        cue::dsp::ApiEQ eq3;
        eq3.prepare (sr, 2);
        cue::dsp::ApiEQ::Bands g3 {};
        g3[3] = { 8000.0f, 12.0f, 0.70f };
        eq3.setParams (g3, false, true);
        eq3.setEnabled (true);
        const auto shelf = magnitudeAt (sr, 16000.0, 0.05, [&] (auto& b) { eq3.process (b); }, 400);
        check (std::abs (20.0 * std::log10 (shelf) - 12.0) < 0.6,
               "ApiEQ HF shelf +12 dB an octave above corner (dB)",
               20.0 * std::log10 (shelf), 12.0, 0.6);

        // The same shelf parked at the top of its range: the corner clamps to
        // just under Nyquist, and the band must still tilt rather than
        // silently becoming a bypass, which is what a hard cutoff guard did.
        cue::dsp::ApiEQ eq4;
        eq4.prepare (sr, 2);
        cue::dsp::ApiEQ::Bands g4 {};
        g4[3] = { 20000.0f, 12.0f, 0.70f };
        eq4.setParams (g4, false, true);
        eq4.setEnabled (true);
        const auto nyquistShelf = magnitudeAt (sr, 18000.0, 0.05, [&] (auto& b) { eq4.process (b); }, 400);
        check (20.0 * std::log10 (nyquistShelf) > 0.5,
               "ApiEQ HF shelf at 20 kHz is not bypassed (dB, want > 0.5)",
               20.0 * std::log10 (nyquistShelf), 1.2, 0.7);
    }

    // ------------------------------------------------------------------
    // 5. Halftime interpolator: HF retention on the replayed grain
    // ------------------------------------------------------------------
    {
        const double sr = 48000.0;
        juce::dsp::ProcessSpec spec { sr, 512, 2 };
        cue::dsp::CueHalftime ht;
        ht.prepare (spec);
        ht.setParams (400.0f, 20.0f, 0, 1.0f);
        // 15 kHz replayed at half speed: RMS must survive the interpolator
        const int block = 512;
        juce::AudioBuffer<float> buf (2, block);
        double phase = 0.0, acc = 0.0; long cnt = 0;
        for (int b = 0; b < 200; ++b)
        {
            for (int i = 0; i < block; ++i)
            { const auto v=(float)(0.5*std::sin(phase)); phase += juce::MathConstants<double>::twoPi*15000.0/sr;
              buf.setSample(0,i,v); buf.setSample(1,i,v); }
            ht.process (buf);
            if (b > 60) for (int i = 0; i < block; ++i) { const auto v=(double)buf.getSample(0,i); acc+=v*v; ++cnt; }
        }
        const auto rmsDb = 20.0*std::log10 (std::sqrt (acc/(double)cnt) / (0.5/std::sqrt(2.0)));
        check (rmsDb > -1.2, "CueHalftime 15 kHz retention at 0.5x (dB)", rmsDb, 0.0, 1.2);
    }

    // ------------------------------------------------------------------
    // 6. Parallel-mix alignment: MIX=0 must return the input untouched
    // ------------------------------------------------------------------
    {
        juce::dsp::ProcessSpec spec { 48000.0, 512, 2 };
        cue::dsp::CueAmp amp;
        amp.prepare (spec);
        amp.setParams (5, 20.0f, 3.0f, -2.0f, 4.0f, 0.0f, 0.0f);   // MIX = 0
        const int block = 512, lat = amp.getLatencySamples();
        note ("CueAmp reported latency (samples)", lat);
        juce::AudioBuffer<float> buf (2, block);
        std::vector<float> input, output;
        double phase = 0.0;
        for (int b = 0; b < 40; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto s = (float) (0.4 * std::sin (phase) + 0.2 * std::sin (7.3 * phase));
                phase += juce::MathConstants<double>::twoPi * 700.0 / 48000.0;
                buf.setSample (0, i, s); buf.setSample (1, i, s);
                input.push_back (s);
            }
            amp.process (buf);
            for (int i = 0; i < block; ++i) output.push_back (buf.getSample (0, i));
        }
        double worst = 0.0;
        for (size_t i = 2048; i + (size_t) lat < input.size(); ++i)
            worst = std::max (worst, (double) std::abs (output[i + (size_t) lat] - input[i]));
        check (worst < 1.0e-5, "CueAmp MIX=0 passes the dry, latency-aligned", worst, 0.0, 1.0e-5);

        // Same for the saturator and the crusher: MIX=0 must be the input.
        auto mixZero = [] (auto& module, int latency, const char* name)
        {
            const int blk = 512;
            juce::AudioBuffer<float> b2 (2, blk);
            std::vector<float> in, out;
            double ph = 0.0;
            for (int b = 0; b < 40; ++b)
            {
                for (int i = 0; i < blk; ++i)
                {
                    const auto s = (float) (0.4 * std::sin (ph) + 0.2 * std::sin (5.1 * ph));
                    ph += juce::MathConstants<double>::twoPi * 900.0 / 48000.0;
                    b2.setSample (0, i, s); b2.setSample (1, i, s);
                    in.push_back (s);
                }
                module.process (b2);
                for (int i = 0; i < blk; ++i) out.push_back (b2.getSample (0, i));
            }
            double w = 0.0;
            for (size_t i = 2048; i + (size_t) latency < in.size(); ++i)
                w = std::max (w, (double) std::abs (out[i + (size_t) latency] - in[i]));
            check (w < 1.0e-5, name, w, 0.0, 1.0e-5);
        };
        cue::dsp::CueSaturation sat; sat.prepare (spec); sat.setParams (18.0f, 3.0f, 1, 0.0f);
        mixZero (sat, sat.getLatencySamples(), "CueSaturation MIX=0 passes the dry");
        cue::dsp::CueCrusher cr; cr.prepare (spec); cr.setParams (4.0f, 6, 12.0f, 0.0f, 0);
        mixZero (cr, cr.getLatencySamples(), "CueCrusher MIX=0 passes the dry");
        note ("CueCrusher / IronStage latency (samples)", cr.getLatencySamples());
        note ("CueSaturation latency (samples)", sat.getLatencySamples());
    }

    // ------------------------------------------------------------------
    // 7. Every oversampling module keeps its delay while switched off, so the
    //    rack's reported latency is constant regardless of what is engaged.
    // ------------------------------------------------------------------
    {
        juce::dsp::ProcessSpec spec { 48000.0, 512, 2 };
        auto impulseDelay = [] (auto& module, const char* name, int expected)
        {
            juce::AudioBuffer<float> b (2, 512);
            b.clear();
            b.setSample (0, 8, 1.0f);
            b.setSample (1, 8, 1.0f);
            module.processBypassed (b);
            int at = -1;
            for (int i = 0; i < 512; ++i)
                if (std::abs (b.getSample (0, i) - 1.0f) < 1.0e-6f) { at = i; break; }
            check (at == 8 + expected, name, at - 8, expected, 0.0);
        };
        cue::dsp::CueAmp amp;        amp.prepare (spec);
        cue::dsp::CueSaturation sat; sat.prepare (spec);
        cue::dsp::CueCrusher cr;     cr.prepare (spec);
        impulseDelay (amp, "CueAmp bypass delay == reported latency", amp.getLatencySamples());
        impulseDelay (sat, "CueSaturation bypass delay == reported latency", sat.getLatencySamples());
        impulseDelay (cr,  "CueCrusher bypass delay == reported latency", cr.getLatencySamples());
        note ("total constant rack latency (samples)",
              amp.getLatencySamples() + sat.getLatencySamples() + cr.getLatencySamples() + 172);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASS" : "FAILURES",
                 failures, failures == 1 ? "" : "s");
    return failures;
}
