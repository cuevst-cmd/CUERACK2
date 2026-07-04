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
    // 1/4, MIX = dry/wet.
    // ========================================================================
    class CueHalftime
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sr  = spec.sampleRate;
            nCh = juce::jmin (2, (int) spec.numChannels);
            bufLen = juce::jmax (1, (int) std::ceil (sr * 5.0));
            ring.setSize (2, bufLen);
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

        void setParams (float windowMs, float smoothMs, int speedIdx, float mix01)
        {
            pendingWindow = juce::jmax (16, (int) std::round (sr * juce::jlimit (40.0f, 1200.0f, windowMs) * 0.001));
            pendingFade   = juce::jmax (8,  (int) std::round (sr * juce::jlimit (1.0f, 100.0f, smoothMs) * 0.001));
            pendingSpeed  = speedIdx == 1 ? 0.25 : 0.5;
            mix           = juce::jlimit (0.0f, 1.0f, mix01);
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto n = buffer.getNumSamples();
            const auto channels = juce::jmin (nCh, buffer.getNumChannels());

            for (int i = 0; i < n; ++i)
            {
                // ---- write "now" into the ring
                for (int ch = 0; ch < channels; ++ch)
                    ring.setSample (ch, writePos, buffer.getSample (ch, i));

                // ---- new grain: jump to now, crossfade from the old reader
                if (grainPos >= grainLen)
                {
                    prevPos       = curStart + (double) grainLen * speed;   // old reader keeps rolling
                    curStart      = (double) writePos;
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
        float readInterp (int ch, double pos) const
        {
            const auto len = (double) bufLen;
            auto p = std::fmod (pos, len);
            if (p < 0.0)
                p += len;

            const auto i0 = (int) p;
            const auto i1 = (i0 + 1) % bufLen;
            const auto frac = (float) (p - (double) i0);

            return ring.getSample (ch, i0) * (1.0f - frac)
                 + ring.getSample (ch, i1) * frac;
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
        float mix = 1.0f;
    };
}
