// ============================================================================
// DynamicsTests — offline verification harness for the optical/tube compressor
// and ApiLimiter.
// Not part of the plugin build; compiled standalone against the JUCE modules:
//
//   g++ -O1 -std=c++17 -I <JUCE>/modules -I <repo>/Source \
//       -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 \
//       DynamicsTests.cpp juce_core.o juce_events.o juce_audio_basics.o juce_dsp.o \
//       -pthread -o dyntests && ./dyntests
// Add any platform libraries required by the local JUCE build.
// ============================================================================

#include <cstdio>
#include <cmath>
#include <algorithm>
#include <limits>
#include "DSP/ApiCompressor.h"
#include "DSP/ApiLimiter.h"

namespace
{
    constexpr double kSr = 48000.0;
    constexpr int kBlock = 512;
    int failures = 0;

    void check (bool ok, const char* name, double got, double expected, double tol)
    {
        std::printf ("%-52s %s  (got %8.3f, want %8.3f +/-%.3f)\n",
                     name, ok ? "PASS" : "FAIL", got, expected, tol);
        if (! ok) ++failures;
    }

    void checkTrue (bool ok, const char* name)
    {
        std::printf ("%-52s %s\n", name, ok ? "PASS" : "FAIL");
        if (! ok) ++failures;
    }

    // run seconds of a stereo sine through a processor functor
    template <typename Fn>
    juce::AudioBuffer<float> runSine (double freq, float peakLin, double seconds, Fn&& perBlock)
    {
        const auto total = (int) (kSr * seconds);
        juce::AudioBuffer<float> out (2, total);
        juce::AudioBuffer<float> block (2, kBlock);

        double phase = 0.0;
        const auto inc = juce::MathConstants<double>::twoPi * freq / kSr;

        int written = 0;
        while (written < total)
        {
            const auto n = std::min (kBlock, total - written);
            block.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                const auto v = peakLin * (float) std::sin (phase);
                phase += inc;
                block.setSample (0, i, v);
                block.setSample (1, i, v);
            }
            perBlock (block);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, written, block, ch, 0, n);
            written += n;
        }
        return out;
    }

    double rmsDbLastPortion (const juce::AudioBuffer<float>& b, double fraction)
    {
        const auto start = (int) (b.getNumSamples() * (1.0 - fraction));
        double acc = 0.0;
        for (int i = start; i < b.getNumSamples(); ++i)
        {
            const auto v = b.getSample (0, i);
            acc += (double) v * v;
        }
        return 10.0 * std::log10 (acc / std::max (1, b.getNumSamples() - start) + 1.0e-20);
    }

    double rmsDbChannelLastPortion (const juce::AudioBuffer<float>& b, int channel, double fraction)
    {
        const auto start = (int) (b.getNumSamples() * (1.0 - fraction));
        double acc = 0.0;
        for (int i = start; i < b.getNumSamples(); ++i)
        {
            const auto v = b.getSample (channel, i);
            acc += (double) v * v;
        }
        return 10.0 * std::log10 (acc / std::max (1, b.getNumSamples() - start) + 1.0e-20);
    }

    bool hasNanOrInf (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)))
                    return true;
        return false;
    }

    #define MAKE_COMP(name) \
        cue::dsp::ApiCompressor name; \
        name.prepare ({ kSr, (juce::uint32) kBlock, 2 })
}

//==============================================================================
static void testCompressorRatio()
{
    // 1 kHz sine, -6 dB peak (-9.0 dB RMS); thresh -20, 4:1, hard knee, API VCA.
    // over = 11.0 dB -> expected GR = 11.0 * (1/4 - 1) = -8.25 dB
    MAKE_COMP(comp);
    auto out  = runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), 2.0, [&] (auto& b)
    {
        comp.setParams (-20.0f, 3, 0, 0.3f, 0, 0, false, 0.0f, 1.0f);
        comp.process (b);
    });

    const auto gr = comp.getGainReductionDb();
    check (std::abs (gr - (-8.25)) < 1.0, "comp: 4:1 hard-knee steady-state GR", gr, -8.25, 1.0);

    const auto outDb = rmsDbLastPortion (out, 0.25);
    check (std::abs (outDb - (-9.0 - 8.25)) < 1.2, "comp: output level tracks GR", outDb, -17.25, 1.2);
    checkTrue (! hasNanOrInf (out), "comp: output finite (4:1 test)");
}

static void testCompressorLimRatio()
{
    // LIM (inf:1): GR should approx equal the full overshoot (11 dB)
    MAKE_COMP(comp);
    runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), 2.0, [&] (auto& b)
    {
        comp.setParams (-20.0f, 6, 0, 0.3f, 0, 0, false, 0.0f, 1.0f);
        comp.process (b);
    });
    const auto gr = comp.getGainReductionDb();
    check (std::abs (gr - (-11.0)) < 1.0, "comp: LIM (inf:1) GR equals overshoot", gr, -11.0, 1.0);
}

static void testCompressorBelowThreshold()
{
    MAKE_COMP(comp);
    auto out  = runSine (1000.0, juce::Decibels::decibelsToGain (-40.0f), 1.0, [&] (auto& b)
    {
        comp.setParams (-10.0f, 3, 0, 0.3f, 0, 0, false, 0.0f, 1.0f);
        comp.process (b);
    });
    const auto gr = comp.getGainReductionDb();
    check (gr > -0.1, "comp: no GR below threshold", gr, 0.0, 0.1);
    const auto outDb = rmsDbLastPortion (out, 0.5);
    check (std::abs (outDb - (-43.0)) < 0.8, "comp: unity transfer below threshold", outDb, -43.0, 0.8);
}

static void testCompressorModes()
{
    // VCA/RMS and Opto/peak use independent detector and envelope paths, but
    // both retain the selected steady-state transfer after peak calibration.
    MAKE_COMP(c1);
    runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), 1.5, [&] (auto& b)
    {
        c1.setParams (-20.0f, 3, 2, 0.3f, 1, 0, false, 0.0f, 1.0f);
        c1.process (b);
    });
    MAKE_COMP(c2);
    runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), 1.5, [&] (auto& b)
    {
        c2.setParams (-20.0f, 3, 2, 0.3f, 1, 0, true, 0.0f, 1.0f);
        c2.process (b);
    });
    const auto vca = c1.getGainReductionDb(), opto = c2.getGainReductionDb();
    std::printf ("    (API VCA GR %.2f dB, OPTO T4 GR %.2f dB)\n", vca, opto);
    checkTrue (std::abs (vca - opto) < 1.0 && vca < -6.0f && opto < -6.0f,
               "comp: VCA/Opto modes retain calibrated steady-state ratio");
}

static void testThrust()
{
    // 60 Hz content should trigger much less GR with Thrust LOUD than NORM
    MAKE_COMP(cNorm);
    runSine (60.0, juce::Decibels::decibelsToGain (-6.0f), 1.5, [&] (auto& b)
    {
        cNorm.setParams (-20.0f, 3, 0, 0.3f, 0, 0, false, 0.0f, 1.0f);
        cNorm.process (b);
    });
    MAKE_COMP(cLoud);
    runSine (60.0, juce::Decibels::decibelsToGain (-6.0f), 1.5, [&] (auto& b)
    {
        cLoud.setParams (-20.0f, 3, 0, 0.3f, 0, 2, false, 0.0f, 1.0f);
        cLoud.process (b);
    });
    const auto grNorm = cNorm.getGainReductionDb(), grLoud = cLoud.getGainReductionDb();
    std::printf ("    (60Hz GR: NORM %.2f dB, LOUD %.2f dB)\n", grNorm, grLoud);
    checkTrue (grLoud - grNorm > 3.0, "comp: Thrust LOUD ignores bass (>3dB less GR)");

    // ...and 1 kHz should be nearly unaffected (1 kHz-normalised tilt)
    MAKE_COMP(k1);
    runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), 1.5, [&] (auto& b)
    {
        k1.setParams (-20.0f, 3, 0, 0.3f, 0, 2, false, 0.0f, 1.0f);
        k1.process (b);
    });
    check (std::abs (k1.getGainReductionDb() - (-8.25)) < 1.5,
           "comp: Thrust calibrated at 1 kHz", k1.getGainReductionDb(), -8.25, 1.5);
}

static float compressorTailAfterBurst (double burstSeconds, bool optoMode)
{
    MAKE_COMP(comp);

    runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), burstSeconds, [&] (auto& b)
    {
        comp.setParams (-20.0f, 3, 5, 0.10f, 1, 0, optoMode, 0.0f, 1.0f);
        comp.process (b);
    });

    juce::AudioBuffer<float> silence (2, kBlock);
    auto remaining = (int) (0.12 * kSr);
    while (remaining > 0)
    {
        const auto n = std::min (kBlock, remaining);
        silence.setSize (2, n, false, false, true);
        silence.clear();
        comp.setParams (-20.0f, 3, 5, 0.10f, 1, 0, optoMode, 0.0f, 1.0f);
        comp.process (silence);
        remaining -= n;
    }

    return -comp.getGainReductionDb();
}

static void testOpticalMemory()
{
    const auto shortTail = compressorTailAfterBurst (0.025, true);
    const auto sustainedTail = compressorTailAfterBurst (1.0, true);
    const auto vcaTail = compressorTailAfterBurst (1.0, false);
    std::printf ("    (GR after 120ms silence: Opto short %.2f dB, Opto sustained %.2f dB, VCA %.2f dB)\n",
                 shortTail, sustainedTail, vcaTail);
    checkTrue (sustainedTail > shortTail + 1.5f,
               "comp: sustained audio charges slower optical release memory");
    checkTrue (sustainedTail > vcaTail + 1.0f,
               "comp: Opto recovery is program-dependent versus VCA");
}

static void testCompressorModeTransition()
{
    MAKE_COMP(comp);
    juce::AudioBuffer<float> block (2, kBlock);
    double phase = 0.0;
    const auto phaseIncrement = juce::MathConstants<double>::twoPi * 997.0 / kSr;
    float previous = 0.0f, previousPrevious = 0.0f;
    float maxSecondDifference = 0.0f;

    for (int blockIndex = 0; blockIndex < 80; ++blockIndex)
    {
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const auto sample = 0.35f * (float) std::sin (phase);
            phase += phaseIncrement;
            block.setSample (0, i, sample);
            block.setSample (1, i, sample);
        }

        const auto opto = blockIndex >= 40;
        comp.setParams (-20.0f, 3, 3, 0.3f, 1, 0, opto, 0.0f, 1.0f);
        comp.process (block);

        if (blockIndex >= 39)
            for (int i = 0; i < block.getNumSamples(); ++i)
            {
                const auto current = block.getSample (0, i);
                const auto secondDifference = current - 2.0f * previous + previousPrevious;
                maxSecondDifference = std::max (maxSecondDifference, std::abs (secondDifference));
                previousPrevious = previous;
                previous = current;
            }
        else
        {
            previousPrevious = block.getSample (0, block.getNumSamples() - 2);
            previous = block.getSample (0, block.getNumSamples() - 1);
        }
    }

    check (maxSecondDifference < 0.02f, "comp: VCA/Opto automation is click-free",
           maxSecondDifference, 0.0, 0.02);
}

static void testCompressorFormats()
{
    for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        cue::dsp::ApiCompressor comp;
        comp.prepare ({ sampleRate, 257, 1 });
        juce::AudioBuffer<float> mono (1, 257);
        for (int i = 0; i < mono.getNumSamples(); ++i)
            mono.setSample (0, i, 0.75f * std::sin ((float) i * 0.317f));
        comp.setParams (-24.0f, 6, 0, 0.05f, 2, 2, true, 12.0f, 1.0f);
        comp.process (mono);
        checkTrue (! hasNanOrInf (mono), "comp: mono remains finite across sample rates");
    }
}

static void testCompressorStereoLink()
{
    MAKE_COMP(comp);
    constexpr auto seconds = 1.5;
    const auto total = (int) (kSr * seconds);
    juce::AudioBuffer<float> out (2, total), block (2, kBlock);
    double phase = 0.0;
    const auto phaseIncrement = juce::MathConstants<double>::twoPi * 1000.0 / kSr;

    for (int written = 0; written < total;)
    {
        const auto n = std::min (kBlock, total - written);
        block.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            const auto sine = (float) std::sin (phase);
            phase += phaseIncrement;
            block.setSample (0, i, juce::Decibels::decibelsToGain (-6.0f) * sine);
            block.setSample (1, i, juce::Decibels::decibelsToGain (-30.0f) * sine);
        }
        comp.setParams (-20.0f, 3, 2, 0.3f, 0, 0, false, 0.0f, 1.0f);
        comp.process (block);
        for (int channel = 0; channel < 2; ++channel)
            out.copyFrom (channel, written, block, channel, 0, n);
        written += n;
    }

    const auto leftAttenuation = rmsDbChannelLastPortion (out, 0, 0.25) - (-9.0103);
    const auto rightAttenuation = rmsDbChannelLastPortion (out, 1, 0.25) - (-33.0103);
    check (std::abs (leftAttenuation - rightAttenuation) < 0.35,
           "comp: stronger channel applies linked GR to both channels",
           leftAttenuation - rightAttenuation, 0.0, 0.35);
}

static void testCompressorMeterPeakHold()
{
    MAKE_COMP(comp);
    runSine (1000.0, juce::Decibels::decibelsToGain (-6.0f), 0.5, [&] (auto& b)
    {
        comp.setParams (-20.0f, 3, 0, 0.05f, 0, 0, false, 0.0f, 1.0f);
        comp.process (b);
    });

    juce::AudioBuffer<float> silence (2, kBlock);
    silence.clear();
    for (int block = 0; block < 100; ++block)
    {
        comp.setParams (-20.0f, 3, 0, 0.05f, 0, 0, false, 0.0f, 1.0f);
        comp.process (silence);
    }

    const auto endState = comp.getGainReductionDb();
    const auto heldPeak = comp.consumeGainReductionPeakDb();
    const auto consumedAgain = comp.consumeGainReductionPeakDb();
    checkTrue (endState > -0.5f, "comp meter: gain cell recovers after transient");
    checkTrue (heldPeak < -5.0f, "comp meter: transient GR held until UI poll");
    check (std::abs (consumedAgain - endState) < 0.05f,
           "comp meter: no-new-block poll retains latest GR",
           consumedAgain, endState, 0.05);
}

static void testTubePathAndParallelMix()
{
    MAKE_COMP(offComp);
    juce::AudioBuffer<float> bypassed (2, kBlock), bypassReference (2, kBlock);
    for (int i = 0; i < kBlock; ++i)
    {
        const auto sample = 0.7f * std::sin ((float) i * 0.173f);
        bypassed.setSample (0, i, sample);
        bypassed.setSample (1, i, -sample * 0.63f);
    }
    bypassReference.makeCopyOf (bypassed);
    offComp.setParams (-30.0f, 6, 0, 2.0f, 0, 2, true, 24.0f, 1.0f);
    offComp.setEnabled (false);
    offComp.process (bypassed);
    float bypassError = 0.0f;
    for (int ch = 0; ch < bypassed.getNumChannels(); ++ch)
        for (int i = 0; i < bypassed.getNumSamples(); ++i)
            bypassError = std::max (bypassError, std::abs (bypassed.getSample (ch, i)
                                                          - bypassReference.getSample (ch, i)));
    check (bypassError < 1.0e-7f, "comp: initial power bypass is bit-transparent",
           bypassError, 0.0, 1.0e-7);

    // Once the 30 ms control ramp settles, MIX=0 must be the untouched input.
    MAKE_COMP(dryComp);
    const auto dryOut = runSine (997.0, juce::Decibels::decibelsToGain (-6.0f), 0.25, [&] (auto& b)
    {
        dryComp.setParams (10.0f, 1, 3, 0.3f, 2, 0, false, 24.0f, 0.0f);
        dryComp.process (b);
    });
    const auto dryDb = rmsDbLastPortion (dryOut, 0.40);
    check (std::abs (dryDb - (-9.01)) < 0.08,
           "comp: MIX=0 settles to exact dry level", dryDb, -9.01, 0.08);

    // Pathological gain is allowed to colour heavily but the analogue rail
    // must keep finite input bounded even if the rack limiter comes first.
    MAKE_COMP(hotComp);
    float maxSample = 0.0f;
    const auto hotOut = runSine (211.0, juce::Decibels::decibelsToGain (12.0f), 0.5, [&] (auto& b)
    {
        hotComp.setParams (10.0f, 1, 3, 0.3f, 2, 0, false, 24.0f, 1.0f);
        hotComp.process (b);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                maxSample = std::max (maxSample, std::abs (b.getSample (ch, i)));
    });
    checkTrue (! hasNanOrInf (hotOut), "comp: hot tube path remains finite");
    check (maxSample < 9.0f, "comp: analogue output rail is bounded",
           maxSample, 8.0, 1.0);

    MAKE_COMP(hostileComp);
    juce::AudioBuffer<float> hostile (2, 32);
    for (int ch = 0; ch < hostile.getNumChannels(); ++ch)
        for (int i = 0; i < hostile.getNumSamples(); ++i)
            hostile.setSample (ch, i, (i & 1) != 0
                                      ? std::numeric_limits<float>::max()
                                      : -std::numeric_limits<float>::max());
    hostileComp.setParams (10.0f, 6, 0, 0.05f, 0, 0, false, 24.0f, 1.0f);
    hostileComp.process (hostile);
    checkTrue (! hasNanOrInf (hostile), "comp: maximum finite float input cannot create NaN");
}

//==============================================================================
static void testLimiterBrickwall()
{
    cue::dsp::ApiLimiter lim;
    lim.prepare ({ kSr, (juce::uint32) kBlock, 2 });

    const auto ceiling = juce::Decibels::decibelsToGain (-1.0f);

    // hostile program: hot sine + periodic clicks
    juce::Random rnd (42);
    float maxOut = 0.0f;
    auto out = runSine (97.0, juce::Decibels::decibelsToGain (3.0f), 2.0, [&] (auto& b)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (rnd.nextInt (1500) == 0)
            {
                b.setSample (0, i, 1.8f);
                b.setSample (1, i, -1.8f);
            }

        lim.setParams (6.0f, -1.0f, 100.0f);
        lim.process (b);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                maxOut = std::max (maxOut, std::abs (b.getSample (ch, i)));
    });

    checkTrue (maxOut <= ceiling + 1.0e-4f, "lim: output never exceeds ceiling");
    std::printf ("    (max out %.5f, ceiling %.5f)\n", maxOut, ceiling);
    checkTrue (lim.getGainReductionDb() < -3.0f, "lim: meter reports reduction");
    checkTrue (! hasNanOrInf (out), "lim: output finite");
}

static void testLimiterLatency()
{
    cue::dsp::ApiLimiter lim;
    lim.prepare ({ kSr, (juce::uint32) kBlock, 2 });
    lim.setParams (0.0f, -0.1f, 100.0f);

    const auto latency = lim.getLatencySamples();

    juce::AudioBuffer<float> b (2, kBlock);
    b.clear();
    b.setSample (0, 10, 0.5f);
    b.setSample (1, 10, 0.5f);
    lim.processBypassed (b);

    int found = -1;
    for (int i = 0; i < kBlock; ++i)
        if (std::abs (b.getSample (0, i) - 0.5f) < 1.0e-6f)
            { found = i; break; }

    check (found == 10 + latency, "lim: bypass delay equals reported latency",
           found, 10 + latency, 0.0);
    std::printf ("    (lookahead = %d samples @ 48k)\n", latency);
}

static void testLimiterTransparent()
{
    // -12 dB signal, ceiling -1: no reduction expected, level preserved
    cue::dsp::ApiLimiter lim;
    lim.prepare ({ kSr, (juce::uint32) kBlock, 2 });
    auto out = runSine (500.0, juce::Decibels::decibelsToGain (-12.0f), 1.0, [&] (auto& b)
    {
        lim.setParams (0.0f, -1.0f, 100.0f);
        lim.process (b);
    });
    const auto outDb = rmsDbLastPortion (out, 0.5);
    check (std::abs (outDb - (-15.0)) < 0.6, "lim: transparent below ceiling", outDb, -15.0, 0.6);
    checkTrue (lim.getGainReductionDb() > -0.2f, "lim: no GR below ceiling");
}

//==============================================================================
int main()
{
    std::printf ("== CUE RACK dynamics verification ==\n\n");

    testCompressorRatio();
    testCompressorLimRatio();
    testCompressorBelowThreshold();
    testCompressorModes();
    testThrust();
    testOpticalMemory();
    testCompressorModeTransition();
    testCompressorFormats();
    testCompressorStereoLink();
    testCompressorMeterPeakHold();
    testTubePathAndParallelMix();
    std::printf ("\n");
    testLimiterBrickwall();
    testLimiterLatency();
    testLimiterTransparent();

    std::printf ("\n%s (%d failure%s)\n",
                 failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED",
                 failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
