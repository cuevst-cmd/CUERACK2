#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "IronStage.h"

#include <array>
#include <cmath>

namespace cue::dsp
{
    // ========================================================================
    // CueCrusher — bit-depth quantiser + sample-rate reducer, with the drive
    // control pushing into an IronStage so "DRIVE" carries the 2520 flavour.
    // ========================================================================
    class CueCrusher
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            iron.prepare (spec);
            dryBuffer.setSize ((int) spec.numChannels, (int) spec.maximumBlockSize);   // no audio-thread allocs
            reset();
        }

        void reset()
        {
            holdCount[0] = holdCount[1] = 0;
            holdSample[0] = holdSample[1] = 0.0f;
            randomState[0] = 0x6d2b79f5u;
            randomState[1] = 0x1b56c4e9u;
            iron.reset();
        }

        void setParams (float bits_, int rateDivide_, float driveDb, float mix01,
                        int modeIndex)
        {
            bits       = juce::jlimit (1.0f, 16.0f, bits_);
            rateDivide = juce::jmax (1, rateDivide_);
            driveGain  = juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 24.0f, driveDb));
            mode       = juce::jlimit (0, 2, modeIndex);
            const auto modelColour = mode == 0 ? 0.20f : (mode == 1 ? 0.10f : 0.0f);
            iron.setAmount (juce::jlimit (0.0f, 1.0f,
                                          modelColour + driveDb / 24.0f * 0.65f));
            mix        = juce::jlimit (0.0f, 1.0f, mix01);
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());

            dryBuffer.makeCopyOf (buffer, true);

            // drive into the iron
            buffer.applyGain (0, n, driveGain);
            iron.process (buffer);

            const auto steps = std::pow (2.0f, bits - 1.0f);

            for (int ch = 0; ch < nCh; ++ch)
            {
                auto* d   = buffer.getWritePointer (ch);
                auto& cnt = holdCount[ch];
                auto& smp = holdSample[ch];

                for (int i = 0; i < n; ++i)
                {
                    // sample-rate reduction: hold every Nth sample
                    if (cnt <= 0)
                    {
                        auto quantiserInput = d[i];
                        cnt = rateDivide;

                        // Each front-panel model now has a distinct signal path:
                        // SP-1200 adds low-level TPDF dither, S900 uses a simple
                        // companded quantiser, and CHIPTUNE is deliberately hard.
                        if (mode == 0)
                            quantiserInput += triangularDither (ch) / steps;
                        else if (mode == 1)
                        {
                            const auto magnitude = std::sqrt (std::abs (
                                juce::jlimit (-1.0f, 1.0f, quantiserInput)));
                            quantiserInput = std::copysign (magnitude, quantiserInput);
                        }

                        smp = std::floor (quantiserInput * steps + 0.5f) / steps;
                        if (mode == 1)
                            smp = std::copysign (smp * smp, smp);
                    }
                    --cnt;

                    d[i] = smp;
                }
            }

            for (int ch = 0; ch < nCh; ++ch)
            {
                auto* wet = buffer.getWritePointer (ch);
                auto* dry = dryBuffer.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                    wet[i] = dry[i] * (1.0f - mix) + wet[i] * mix;
            }
        }

    private:
        float triangularDither (int channel) noexcept
        {
            auto next = [this, channel]() noexcept
            {
                auto& state = randomState[(size_t) channel];
                state = state * 1664525u + 1013904223u;
                return (float) (state >> 8) * (1.0f / 16777216.0f);
            };

            return (next() - next()) * 0.5f;
        }

        IronStage iron;
        juce::AudioBuffer<float> dryBuffer;
        float bits = 16.0f, driveGain = 1.0f, mix = 1.0f;
        int rateDivide = 1;
        int mode = 0;
        int holdCount[2] { 0, 0 };
        float holdSample[2] { 0.0f, 0.0f };
        std::array<juce::uint32, 2> randomState { 0x6d2b79f5u, 0x1b56c4e9u };
    };
}
