#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>

namespace cue::dsp
{
    // ========================================================================
    // CueSaturation — zero-latency valve/iron colour stage for the web rack.
    // All state is fixed-size and parameter changes are smoothed; process()
    // performs no allocation, locking, or coefficient construction.
    // ========================================================================
    class CueSaturation
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sampleRate = juce::jmax (1.0, spec.sampleRate);
            toneCoefficient = 1.0f - std::exp (
                -juce::MathConstants<float>::twoPi * 1200.0f / (float) sampleRate);
            dcCoefficient = std::exp (
                -juce::MathConstants<float>::twoPi * 10.0f / (float) sampleRate);

            for (auto* smoother : { &driveGain, &makeupGain, &lowGain, &highGain, &mix })
                smoother->reset (sampleRate, 0.025);

            driveGain.setCurrentAndTargetValue (1.0f);
            makeupGain.setCurrentAndTargetValue (1.0f);
            lowGain.setCurrentAndTargetValue (1.0f);
            highGain.setCurrentAndTargetValue (1.0f);
            mix.setCurrentAndTargetValue (1.0f);
            reset();
        }

        void reset() noexcept
        {
            lowState.fill (0.0f);
            dcX.fill (0.0f);
            dcY.fill (0.0f);
        }

        void setParams (float driveDb, float toneDb, int modeIndex, float mix01) noexcept
        {
            const auto safeDrive = juce::jlimit (0.0f, 24.0f, driveDb);
            const auto safeTone = juce::jlimit (-6.0f, 6.0f, toneDb);

            driveGain.setTargetValue (juce::Decibels::decibelsToGain (safeDrive));
            makeupGain.setTargetValue (juce::Decibels::decibelsToGain (-0.65f * safeDrive));
            lowGain.setTargetValue (juce::Decibels::decibelsToGain (-0.5f * safeTone));
            highGain.setTargetValue (juce::Decibels::decibelsToGain (0.5f * safeTone));
            mix.setTargetValue (juce::jlimit (0.0f, 1.0f, mix01));
            mode = juce::jlimit (0, 2, modeIndex);
        }

        void process (juce::AudioBuffer<float>& buffer) noexcept
        {
            const auto channels = juce::jmin (2, buffer.getNumChannels());
            const auto samples = buffer.getNumSamples();

            for (int sample = 0; sample < samples; ++sample)
            {
                const auto inputGain = driveGain.getNextValue();
                const auto outputGain = makeupGain.getNextValue();
                const auto lowBandGain = lowGain.getNextValue();
                const auto highBandGain = highGain.getNextValue();
                const auto wetMix = mix.getNextValue();

                for (int channel = 0; channel < channels; ++channel)
                {
                    auto* data = buffer.getWritePointer (channel);
                    const auto dry = data[sample];

                    auto& low = lowState[(size_t) channel];
                    low += toneCoefficient * (dry - low);
                    const auto toned = low * lowBandGain + (dry - low) * highBandGain;
                    const auto driven = toned * inputGain;

                    float wet = 0.0f;
                    if (mode == 0) // triode: asymmetric, even-order emphasis
                    {
                        constexpr auto bias = 0.18f;
                        const auto biasShape = std::tanh (bias);
                        const auto slope = 1.0f - biasShape * biasShape;
                        wet = (std::tanh (driven + bias) - biasShape) / slope;
                    }
                    else if (mode == 1) // pentode: firmer, odd-order emphasis
                    {
                        wet = std::tanh (1.45f * driven) / 1.45f;
                    }
                    else // iron core: round transformer-style saturation
                    {
                        const auto denominator = std::sqrt (1.0f + driven * driven);
                        wet = driven / denominator
                            + 0.025f * driven * driven / (1.0f + driven * driven);
                    }

                    wet *= outputGain;

                    auto& previousX = dcX[(size_t) channel];
                    auto& previousY = dcY[(size_t) channel];
                    previousY = wet - previousX + dcCoefficient * previousY;
                    previousX = wet;

                    data[sample] = dry + wetMix * (previousY - dry);
                }
            }
        }

    private:
        juce::SmoothedValue<float> driveGain, makeupGain, lowGain, highGain, mix;
        std::array<float, 2> lowState {}, dcX {}, dcY {};
        double sampleRate = 44100.0;
        float toneCoefficient = 0.15f;
        float dcCoefficient = 0.998f;
        int mode = 0;
    };
}
