// ============================================================================
// MeterTests — offline verification of MeterProbe against the EBU Tech 3341
// compliance cases and the BS.1770 gating behaviour.
// Not part of the plugin build; compiled standalone against the JUCE modules:
//
//   g++ -O1 -std=c++17 -I <JUCE>/modules -I <repo>/Source \
//       -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 \
//       MeterTests.cpp juce_core.o juce_events.o juce_audio_basics.o juce_dsp.o \
//       -pthread -o metertests && ./metertests
// Add any platform libraries required by the local JUCE build.
//
// Why these numbers: the -0.691 offset in BS.1770 exactly cancels the
// K-weighting gain at 1 kHz, so a 1 kHz sine at -N dBFS on both channels must
// read -N LUFS. Any error in the filter coefficients, the channel summing, or
// the mean-square arithmetic shows up directly as an offset here.
// ============================================================================

#include <cstdio>
#include <cmath>
#include <algorithm>
#include "DSP/MeterProbe.h"

namespace
{
    constexpr int kBlock = 512;
    int failures = 0;

    void check (bool ok, const char* name, double got, double expected, double tol)
    {
        std::printf ("%-56s %s  (got %8.3f, want %8.3f +/-%.2f)\n",
                     name, ok ? "PASS" : "FAIL", got, expected, tol);
        if (! ok) ++failures;
    }

    void near (const char* name, double got, double expected, double tol)
    {
        check (std::abs (got - expected) <= tol, name, got, expected, tol);
    }

    void checkTrue (bool ok, const char* name)
    {
        std::printf ("%-56s %s\n", name, ok ? "PASS" : "FAIL");
        if (! ok) ++failures;
    }

    // A sine at "dBFS" means its RMS is dBFS below a full-scale sine's RMS,
    // i.e. peak amplitude = 10^(dBFS/20). That is the convention EBU Tech 3341
    // uses for its test signals.
    float amplitudeForDbfs (double dbfs) { return (float) std::pow (10.0, dbfs / 20.0); }

    // Feed `seconds` of a sine into the probe. Channel 1 is silent when
    // stereo == false, which exercises the mono-vs-duplicated-stereo path.
    void feedSine (cue::dsp::MeterProbe& probe, double sr, double freq,
                   float amplitude, double seconds, bool stereo = true,
                   double* phaseInOut = nullptr)
    {
        const auto total = (int) std::llround (sr * seconds);
        juce::AudioBuffer<float> block (2, kBlock);

        double phase = phaseInOut != nullptr ? *phaseInOut : 0.0;
        const auto inc = juce::MathConstants<double>::twoPi * freq / sr;

        int written = 0;
        while (written < total)
        {
            const auto n = std::min (kBlock, total - written);
            block.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                const auto v = amplitude * (float) std::sin (phase);
                phase += inc;
                if (phase > juce::MathConstants<double>::twoPi)
                    phase -= juce::MathConstants<double>::twoPi;
                block.setSample (0, i, v);
                block.setSample (1, i, stereo ? v : 0.0f);
            }
            probe.process (block);
            written += n;
        }

        if (phaseInOut != nullptr)
            *phaseInOut = phase;
    }

    void feedSilence (cue::dsp::MeterProbe& probe, double sr, double seconds)
    {
        feedSine (probe, sr, 1000.0, 0.0f, seconds);
    }
}

//==============================================================================
// EBU Tech 3341 case 1/2: a 1 kHz stereo sine at -23 and -33 dBFS must read
// -23.0 and -33.0 LUFS on momentary, short-term and integrated.
static void testSineCalibration (double sr)
{
    for (const double dbfs : { -23.0, -33.0 })
    {
        cue::dsp::MeterProbe probe;
        probe.prepare (sr, kBlock, 2);
        feedSine (probe, sr, 1000.0, amplitudeForDbfs (dbfs), 10.0);
        const auto m = probe.read();

        char name[128];
        std::snprintf (name, sizeof (name), "%.0f kHz  1k sine %.0f dBFS -> momentary", sr / 1000.0, dbfs);
        near (name, m.lufsM, dbfs, 0.1);
        std::snprintf (name, sizeof (name), "%.0f kHz  1k sine %.0f dBFS -> short-term", sr / 1000.0, dbfs);
        near (name, m.lufsS, dbfs, 0.1);
        std::snprintf (name, sizeof (name), "%.0f kHz  1k sine %.0f dBFS -> integrated", sr / 1000.0, dbfs);
        near (name, m.lufsI, dbfs, 0.1);
    }
}

//==============================================================================
// A mono programme is one channel with weight 1.0. The same signal duplicated
// to both channels sums to +3.01 LU. Both readings are correct BS.1770 for the
// material they describe -- this pins the summing so neither drifts.
static void testChannelSumming (double sr)
{
    cue::dsp::MeterProbe stereo, single;
    stereo.prepare (sr, kBlock, 2);
    single.prepare (sr, kBlock, 2);

    feedSine (stereo, sr, 1000.0, amplitudeForDbfs (-23.0), 6.0, true);
    feedSine (single, sr, 1000.0, amplitudeForDbfs (-23.0), 6.0, false);

    const auto a = stereo.read(), b = single.read();
    near ("dual-mono reads +3.01 LU above one-channel", a.lufsS - b.lufsS, 3.01, 0.1);
}

//==============================================================================
// BS.1770 absolute gate: blocks below -70 LUFS never enter the histogram, so
// silence padding must not drag the integrated value down.
static void testAbsoluteGate (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    feedSilence (probe, sr, 5.0);
    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 10.0);
    feedSilence (probe, sr, 5.0);

    near ("absolute gate: silence excluded from integrated", probe.read().lufsI, -23.0, 0.2);
}

//==============================================================================
// BS.1770 relative gate: material more than 10 LU below the ungated mean is
// dropped. 20 s at -23 plus 20 s at -43 must land at -23, not the -25.6 an
// ungated average would give.
static void testRelativeGate (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 20.0);
    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-43.0), 20.0);

    near ("relative gate: -43 dBFS section excluded", probe.read().lufsI, -23.0, 0.3);
}

//==============================================================================
// Momentary is a 400 ms window and short-term a 3 s window. Neither should
// publish a number until its window is full -- a partially-filled window
// normalises over what it has, which reads plausible but is not the
// specified measurement.
static void testWindowValidity (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 0.2);
    checkTrue (probe.read().lufsM <= -99.0f, "momentary invalid before 400 ms");

    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 0.5);
    const auto mid = probe.read();
    checkTrue (mid.lufsM > -99.0f, "momentary valid after 400 ms");
    checkTrue (mid.lufsS <= -99.0f, "short-term invalid before 3 s");

    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 3.0);
    checkTrue (probe.read().lufsS > -99.0f, "short-term valid after 3 s");
}

//==============================================================================
// RST clears integrated and the true-peak hold but must leave momentary and
// short-term running. Clearing the K-weighting filter state mid-signal would
// put a transient into both.
static void testLoudnessResetScope (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-13.0), 6.0);
    probe.requestLoudnessReset();

    // One block to consume the request, then continue at a new level.
    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 0.05);
    const auto justAfter = probe.read();
    checkTrue (justAfter.lufsI <= -99.0f, "RST clears integrated immediately");
    checkTrue (justAfter.lufsM > -99.0f, "RST leaves momentary running");
    // The hold is cleared, so it can only reflect the quieter post-RST audio.
    checkTrue (justAfter.truePeakMaxDbtp < -20.0f, "RST clears true-peak hold");

    // Integrated must re-converge on the post-reset level only.
    feedSine (probe, sr, 1000.0, amplitudeForDbfs (-23.0), 10.0);
    near ("integrated re-converges on post-RST material", probe.read().lufsI, -23.0, 0.2);
}

//==============================================================================
// Correlation ballistics must not depend on the host buffer size. The same
// signal fed in 64- and 1024-sample blocks has to settle to the same place.
static void testCorrelationIsBlockSizeInvariant (double sr)
{
    const auto runWithBlock = [sr] (int blockSize)
    {
        cue::dsp::MeterProbe probe;
        probe.prepare (sr, blockSize, 2);

        juce::AudioBuffer<float> block (2, blockSize);
        const auto inc = juce::MathConstants<double>::twoPi * 200.0 / sr;
        double phase = 0.0;

        // Hard-panned-out material: L and R in antiphase -> correlation -1.
        for (int b = 0; b < (int) (sr * 2.0) / blockSize; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto v = 0.25f * (float) std::sin (phase);
                phase += inc;
                block.setSample (0, i, v);
                block.setSample (1, i, -v);
            }
            probe.process (block);
        }
        return probe.read().correlation;
    };

    const auto small = runWithBlock (64);
    const auto large = runWithBlock (1024);

    near ("correlation settles to -1 (64-sample blocks)", small, -1.0, 0.05);
    near ("correlation settles to -1 (1024-sample blocks)", large, -1.0, 0.05);
    near ("correlation independent of host buffer size", small - large, 0.0, 0.02);
}

//==============================================================================
// Silence leaves correlation undefined. It must ease back to neutral rather
// than freeze on whatever the last audible block happened to read.
static void testCorrelationRecoversFromSilence (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    juce::AudioBuffer<float> block (2, kBlock);
    const auto inc = juce::MathConstants<double>::twoPi * 200.0 / sr;
    double phase = 0.0;
    for (int b = 0; b < (int) (sr * 2.0) / kBlock; ++b)
    {
        for (int i = 0; i < kBlock; ++i)
        {
            const auto v = 0.25f * (float) std::sin (phase);
            phase += inc;
            block.setSample (0, i, v);
            block.setSample (1, i, -v);
        }
        probe.process (block);
    }
    checkTrue (probe.read().correlation < -0.9f, "correlation reaches -1 on antiphase");

    feedSilence (probe, sr, 3.0);
    checkTrue (probe.read().correlation > 0.9f, "correlation returns to neutral on silence");
}

//==============================================================================
// Sample peaks are consumed by read(). A block-local max published with a
// compare-exchange must not re-publish a peak the UI already took.
static void testPeakConsumption (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    feedSine (probe, sr, 1000.0, 0.5f, 0.5);
    const auto first = probe.read();
    near ("sample peak reported", first.peakL, 0.5, 0.01);

    feedSilence (probe, sr, 0.2);
    checkTrue (probe.read().peakL < 0.001f, "peak not re-published after being consumed");
}

//==============================================================================
// The canonical inter-sample-peak case: a full-scale sine at exactly fs/4 with
// a 45-degree phase offset. Every sample lands on +/-0.7071 (-3.01 dBFS) while
// the reconstructed waveform still reaches 1.0 (0 dBTP). A sample-peak meter
// reports 3 dB of headroom that does not exist.
static void testTruePeakSeesInterSamplePeaks (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, kBlock, 2);

    juce::AudioBuffer<float> block (2, kBlock);
    const auto quarterPi = juce::MathConstants<double>::pi * 0.25;
    const auto halfPi    = juce::MathConstants<double>::halfPi;

    long long i = 0;
    for (int b = 0; b < (int) (sr * 1.0) / kBlock; ++b)
    {
        for (int s = 0; s < kBlock; ++s, ++i)
        {
            const auto v = (float) std::sin (quarterPi + (double) i * halfPi);
            block.setSample (0, s, v);
            block.setSample (1, s, v);
        }
        probe.process (block);
    }

    const auto m = probe.read();
    const auto samplePeakDb = 20.0 * std::log10 (std::max (1.0e-9f, m.peakL));

    near ("sample peak of an fs/4 sine reads -3.01 dBFS", samplePeakDb, -3.01, 0.1);
    near ("true peak recovers the 0 dBTP inter-sample crest", m.truePeakMaxDbtp, 0.0, 0.3);
    checkTrue (m.truePeakMaxDbtp - samplePeakDb > 2.5,
               "true peak exceeds sample peak by ~3 dB");
}

//==============================================================================
// A block longer than the prepared size, or a channel count the oversampler
// was not prepared for, must be survivable rather than an overrun.
static void testOversizedBlockIsSafe (double sr)
{
    cue::dsp::MeterProbe probe;
    probe.prepare (sr, 256, 2);

    juce::AudioBuffer<float> big (2, 4096);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < big.getNumSamples(); ++i)
            big.setSample (ch, i, 0.3f * (float) std::sin (i * 0.05));

    probe.process (big);
    const auto m = probe.read();
    checkTrue (std::isfinite (m.lufsM) && std::isfinite (m.truePeakMaxDbtp),
               "oversized block does not corrupt the probe");
}

//==============================================================================
int main()
{
    std::printf ("\n=== MeterProbe / BS.1770 verification ===\n\n");

    for (const double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("-- %.1f kHz --\n", sr / 1000.0);
        testSineCalibration (sr);
        testChannelSumming (sr);
        testAbsoluteGate (sr);
        testRelativeGate (sr);
        testWindowValidity (sr);
        testLoudnessResetScope (sr);
        testCorrelationIsBlockSizeInvariant (sr);
        testCorrelationRecoversFromSilence (sr);
        testPeakConsumption (sr);
        testTruePeakSeesInterSamplePeaks (sr);
        testOversizedBlockIsSafe (sr);
        std::printf ("\n");
    }

    std::printf ("=== %d failure(s) ===\n\n", failures);
    return failures == 0 ? 0 : 1;
}
