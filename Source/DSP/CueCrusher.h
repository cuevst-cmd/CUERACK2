#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "IronStage.h"

#include <array>
#include <cmath>
#include <vector>

namespace cue::dsp
{
    // ========================================================================
    // CueCrusher — bit-depth quantiser + sample-rate reducer, with the drive
    // control pushing into an IronStage so "DRIVE" carries the 2520 flavour.
    //
    // The iron stage is oversampled, so the parallel dry path is delayed by
    // its reported latency: without that, MIX below 100% comb-filters the top
    // octave instead of blending.
    // ========================================================================
    class CueCrusher
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            iron.prepare (spec);
            maximumBlockSize = juce::jmax (1, (int) spec.maximumBlockSize);
            dryBuffer.setSize ((int) spec.numChannels, maximumBlockSize);   // no audio-thread allocs

            driveSmooth.reset (spec.sampleRate, 0.02);
            mixSmooth.reset   (spec.sampleRate, 0.02);
            driveSmooth.setCurrentAndTargetValue (driveSmooth.getTargetValue());
            mixSmooth.setCurrentAndTargetValue   (mixSmooth.getTargetValue());

            latencySamples = iron.getLatencySamples();
            for (auto& line : dryDelay)
                line.assign ((size_t) juce::jmax (1, latencySamples), 0.0f);

            reset();
        }

        void reset()
        {
            holdCount[0] = holdCount[1] = 0;
            holdSample[0] = holdSample[1] = 0.0f;
            randomState[0] = 0x6d2b79f5u;
            randomState[1] = 0x1b56c4e9u;
            for (auto& line : dryDelay)
                std::fill (line.begin(), line.end(), 0.0f);
            dryDelayWrite = 0;
            iron.reset();
        }

        // The iron stage is oversampled; the module's dry tap is delayed to
        // match, so this is the module's constant end-to-end delay.
        int getLatencySamples() const noexcept   { return latencySamples; }

        // Keeps the module's delay in the chain while it is switched off, so
        // the rack's reported latency never changes with the CRUSH button.
        void processBypassed (juce::AudioBuffer<float>& buffer) noexcept
        {
            delayThroughDryLine (buffer, juce::jmin (2, buffer.getNumChannels()));
        }

        void setParams (float bits_, int rateDivide_, float driveDb, float mix01,
                        int modeIndex)
        {
            bits       = juce::jlimit (1.0f, 16.0f, bits_);
            rateDivide = juce::jmax (1, rateDivide_);
            driveSmooth.setTargetValue (
                juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 24.0f, driveDb)));
            mode       = juce::jlimit (0, 2, modeIndex);
            const auto modelColour = mode == 0 ? 0.20f : (mode == 1 ? 0.10f : 0.0f);
            iron.setAmount (juce::jlimit (0.0f, 1.0f,
                                          modelColour + driveDb / 24.0f * 0.65f));
            mixSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, mix01));
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto samples = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());
            if (samples <= 0 || nCh <= 0)
                return;

            // maximumBlockSize is only a hint in JUCE; chunk so an oversized
            // host block cannot overrun the iron stage or the dry scratch.
            for (int start = 0; start < samples; start += maximumBlockSize)
            {
                juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(),
                                                buffer.getNumChannels(), start,
                                                juce::jmin (maximumBlockSize, samples - start));
                processChunk (chunk, nCh);
            }
        }

    private:
        void processChunk (juce::AudioBuffer<float>& buffer, int nCh)
        {
            const auto n = buffer.getNumSamples();

            dryBuffer.makeCopyOf (buffer, true);

            // Align the dry path with the oversampled iron stage.
            {
                juce::AudioBuffer<float> dryView (dryBuffer.getArrayOfWritePointers(),
                                                  dryBuffer.getNumChannels(), 0, n);
                delayThroughDryLine (dryView, nCh);
            }

            // drive into the iron (ramped — the DRIVE knob is also under the
            // Character macro, so it moves while audio is running)
            {
                const auto g0 = driveSmooth.getCurrentValue();
                const auto g1 = driveSmooth.skip (n);
                if (juce::approximatelyEqual (g0, g1))
                    buffer.applyGain (0, n, g0);
                else
                    buffer.applyGainRamp (0, n, g0, g1);
            }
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
                auto mx = mixSmooth;
                for (int i = 0; i < n; ++i)
                {
                    const auto m = mx.getNextValue();
                    wet[i] = dry[i] + (wet[i] - dry[i]) * m;
                }
                if (ch == nCh - 1)
                    mixSmooth = mx;
            }
        }


        // Runs the module's constant delay over `buffer` in place. Sharing the
        // one ring with the dry tap means switching the module on or off never
        // discards or duplicates samples in flight.
        void delayThroughDryLine (juce::AudioBuffer<float>& buffer, int channels) noexcept
        {
            const auto length = (int) dryDelay[0].size();
            if (latencySamples <= 0 || length <= 0)
                return;

            const auto n = buffer.getNumSamples();
            for (int i = 0; i < n; ++i)
            {
                for (int ch = 0; ch < channels; ++ch)
                {
                    auto* d = buffer.getWritePointer (ch);
                    const auto delayed = dryDelay[(size_t) ch][(size_t) dryDelayWrite];
                    dryDelay[(size_t) ch][(size_t) dryDelayWrite] = d[i];
                    d[i] = delayed;
                }
                dryDelayWrite = (dryDelayWrite + 1) % length;
            }
        }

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
        std::array<std::vector<float>, 2> dryDelay;
        int dryDelayWrite = 0, latencySamples = 0;
        juce::SmoothedValue<float> driveSmooth { 1.0f }, mixSmooth { 1.0f };
        float bits = 16.0f;
        int maximumBlockSize = 512;
        int rateDivide = 1;
        int mode = 0;
        int holdCount[2] { 0, 0 };
        float holdSample[2] { 0.0f, 0.0f };
        std::array<juce::uint32, 2> randomState { 0x6d2b79f5u, 0x1b56c4e9u };
    };
}
