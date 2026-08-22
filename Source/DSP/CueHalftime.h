#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

namespace cue::dsp
{
    // ========================================================================
    // CueHalftime — half/quarter-speed playback (octave-down time stretch).
    //
    // Grain-replay design: audio is written into a ring buffer at full rate;
    // the output replays it in windows at 0.5x (or 0.25x) speed. Each new
    // window jumps the read head back to "now" and the previous reader keeps
    // running briefly so the two can equal-power crossfade — click-free,
    // zero added latency, tempo-agnostic.
    //
    // WINDOW = replay chunk length, SMOOTH = crossfade time, SPEED = 1/2 or
    // 1/4, MIX = dry/wet. When SYNC is on, the window length is derived from
    // the host tempo in bars (1/2, 1, 2, 4, 8) instead of the WINDOW ms knob.
    // ========================================================================
    class CueHalftime
    {
    public:
        static constexpr double kMaxWindowSec = 12.0;   // bounds the synced grain

        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sr  = spec.sampleRate;
            nCh = juce::jmin (2, (int) spec.numChannels);
            // hold the largest possible grain (up to 8 bars, clamped) + margin
            bufLen = juce::jmax (4, (int) std::ceil (sr * (kMaxWindowSec + 1.0)));
            ring.setSize (2, bufLen);
            mixSmooth.reset (sr, 0.02);
            mixSmooth.setCurrentAndTargetValue (mixSmooth.getTargetValue());
            reset();
        }

        void reset()
        {
            ring.clear();
            writePos = 0;
            grainPos = 0;
            grainLen = 0;                 // forces a fresh grain on next block
            curStart = 0.0;
            prevPos  = 0.0;
            fadeTotal = fadeRemaining = 0;
        }

        // barsIdx indexes { 1/2, 1, 2, 4, 8 } bars; beatsPerBar = time-sig
        // numerator; bpm from the host. When sync is off, windowMs is used.
        void setParams (float windowMs, float smoothMs, int speedIdx, float mix01,
                        bool sync = false, int barsIdx = 1, double bpm = 120.0,
                        double beatsPerBar = 4.0)
        {
            double windowSamples;
            if (sync)
            {
                static constexpr double barMult[] { 0.5, 1.0, 2.0, 4.0, 8.0 };
                const auto bars   = barMult[juce::jlimit (0, 4, barsIdx)];
                const auto secs   = bars * beatsPerBar * (60.0 / juce::jmax (20.0, bpm));
                windowSamples = sr * juce::jmin (kMaxWindowSec, secs);
            }
            else
            {
                windowSamples = sr * juce::jlimit (40.0f, 1200.0f, windowMs) * 0.001;
            }

            pendingFade   = juce::jmax (8,  (int) std::round (sr * juce::jlimit (1.0f, 100.0f, smoothMs) * 0.001));
            // never let the reader lap the writer: cap to the ring minus margin
            const auto maxWin = bufLen - pendingFade - 16;
            pendingWindow = juce::jlimit (16, juce::jmax (16, maxWin), (int) std::round (windowSamples));
            pendingSpeed  = speedIdx == 1 ? 0.25 : 0.5;
            mixSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, mix01));
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto n = buffer.getNumSamples();
            const auto channels = juce::jmin (nCh, buffer.getNumChannels());

            for (int i = 0; i < n; ++i)
            {
                const auto mix = mixSmooth.getNextValue();

                // ---- write "now" into the ring
                for (int ch = 0; ch < channels; ++ch)
                    ring.setSample (ch, writePos, buffer.getSample (ch, i));

                // ---- new grain: jump to now, crossfade from the old reader
                if (grainPos >= grainLen)
                {
                    prevPos       = curStart + (double) grainLen * speed;   // old reader keeps rolling
                    // Start two samples behind the write head so the cubic
                    // interpolator's forward taps land on samples that have
                    // actually been written this lap.
                    curStart      = (double) writePos - 2.0;
                    if (curStart < 0.0)
                        curStart += (double) bufLen;
                    grainPos      = 0;
                    grainLen      = pendingWindow;                          // latch at boundaries
                    speed         = pendingSpeed;
                    fadeTotal     = juce::jmin (pendingFade, juce::jmax (8, grainLen / 3));
                    fadeRemaining = grainLen > 0 ? fadeTotal : 0;
                }

                const auto curPos = curStart + (double) grainPos * speed;

                float wCur = 1.0f, wPrev = 0.0f;
                if (fadeRemaining > 0)
                {
                    const auto a = (float) (fadeTotal - fadeRemaining) / (float) fadeTotal;
                    wCur  = std::sin (a * juce::MathConstants<float>::halfPi);
                    wPrev = std::cos (a * juce::MathConstants<float>::halfPi);
                }

                for (int ch = 0; ch < channels; ++ch)
                {
                    const auto wet = readInterp (ch, curPos) * wCur
                                   + (wPrev > 0.0f ? readInterp (ch, prevPos) * wPrev : 0.0f);
                    auto* d = buffer.getWritePointer (ch);
                    d[i] = d[i] * (1.0f - mix) + wet * mix;
                }

                if (fadeRemaining > 0)
                {
                    prevPos += speed;
                    --fadeRemaining;
                }

                writePos = (writePos + 1) % bufLen;
                ++grainPos;
            }
        }

    private:
        // Catmull-Rom, not linear. The reader runs at 0.5x or 0.25x, so this
        // is a resampler and every output sample lands between two stored
        // ones. Linear interpolation there is a fixed -3.9 dB shelf at
        // Nyquist/2 that also modulates with the fraction, which is why the
        // halved audio came back dull and slightly grainy.
        float readInterp (int ch, double pos) const
        {
            const auto len = (double) bufLen;
            auto p = std::fmod (pos, len);
            if (p < 0.0)
                p += len;

            const auto i1 = (int) p;
            const auto frac = (float) (p - (double) i1);
            const auto i0 = (i1 + bufLen - 1) % bufLen;
            const auto i2 = (i1 + 1) % bufLen;
            const auto i3 = (i1 + 2) % bufLen;

            const auto* samples = ring.getReadPointer (ch);
            const auto y0 = samples[i0], y1 = samples[i1];
            const auto y2 = samples[i2], y3 = samples[i3];

            const auto a = 0.5f * (-y0 + 3.0f * y1 - 3.0f * y2 + y3);
            const auto b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const auto c = 0.5f * (y2 - y0);

            return ((a * frac + b) * frac + c) * frac + y1;
        }

        juce::AudioBuffer<float> ring;
        double sr = 44100.0;
        int nCh = 2, bufLen = 1;

        int writePos = 0, grainPos = 0, grainLen = 0;
        double curStart = 0.0, prevPos = 0.0, speed = 0.5;
        int fadeTotal = 0, fadeRemaining = 0;

        int pendingWindow = 16800;
        int pendingFade = 960;
        double pendingSpeed = 0.5;
        juce::SmoothedValue<float> mixSmooth { 1.0f };
    };
}
