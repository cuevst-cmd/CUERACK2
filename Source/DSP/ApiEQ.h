#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "GraphicEQConstants.h"

#include <array>
#include <cmath>

namespace cue::dsp
{
    // Fixed-frequency ten-band graphic EQ. Storage and coefficient work are
    // fixed-capacity; setParams/process are allocation- and lock-free. Each
    // biquad ramps its coefficients so automation and Character moves do not
    // hot-swap a high-Q filter, and bypass uses a short wet/dry ramp while the
    // filters keep running to avoid stale-state transients.
    class ApiEQ
    {
    public:
        using Gains = std::array<float, graphic_eq::bandCount>;

        void prepare (double sampleRate, int numChannels)
        {
            sr = juce::jmax (1.0, sampleRate);
            nCh = juce::jlimit (0, 2, numChannels);
            coefficientRampSamples = juce::jmax (1, juce::roundToInt (sr * 0.02));

            const auto identity = makeIdentityCoefficients();
            for (auto& bandFilters : filters)
                for (auto& filter : bandFilters)
                {
                    filter.reset();
                    filter.setCoefficientsImmediately (identity);
                }

            curGain.fill (0.0f);
            parameterInitialised.fill (false);
            bypassMix.reset (sr, 0.02);
            bypassMix.setCurrentAndTargetValue (1.0f);
            enabledInitialised = false;
        }

        void setEnabled (bool enabled) noexcept
        {
            const auto target = enabled ? 1.0f : 0.0f;
            if (! enabledInitialised)
            {
                bypassMix.setCurrentAndTargetValue (target);
                enabledInitialised = true;
                return;
            }

            bypassMix.setTargetValue (target);
        }

        void setParams (const Gains& gainDb) noexcept
        {
            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                const auto nextGain = gainDb[(size_t) band];
                if (parameterInitialised[(size_t) band]
                    && juce::approximatelyEqual (curGain[(size_t) band], nextGain))
                    continue;

                curGain[(size_t) band] = nextGain;
                const auto coefficients = makeBandCoefficients (band, nextGain);

                if (! parameterInitialised[(size_t) band])
                {
                    parameterInitialised[(size_t) band] = true;
                    for (auto& filter : filters[(size_t) band])
                        filter.setCoefficientsImmediately (coefficients);
                    continue;
                }

                for (auto& filter : filters[(size_t) band])
                    filter.setTargetCoefficients (coefficients, coefficientRampSamples);
            }
        }

        void process (juce::AudioBuffer<float>& buffer) noexcept
        {
            const auto samples = buffer.getNumSamples();
            const auto channels = juce::jmin (nCh, buffer.getNumChannels());
            for (int sample = 0; sample < samples; ++sample)
            {
                const auto wetMix = bypassMix.getNextValue();

                for (int channel = 0; channel < channels; ++channel)
                {
                    auto* data = buffer.getWritePointer (channel);
                    const auto dry = data[sample];
                    auto wet = dry;

                    for (int band = 0; band < graphic_eq::bandCount; ++band)
                        wet = filters[(size_t) band][(size_t) channel].processSample (wet);

                    data[sample] = dry + wetMix * (wet - dry);
                }
            }
        }

    private:
        class SmoothedBiquad
        {
        public:
            void reset() noexcept
            {
                z1 = 0.0f;
                z2 = 0.0f;
            }

            void setCoefficientsImmediately (const juce::IIRCoefficients& coefficients) noexcept
            {
                for (size_t coefficient = 0; coefficient < current.size(); ++coefficient)
                {
                    current[coefficient] = coefficients.coefficients[coefficient];
                    target[coefficient] = current[coefficient];
                    delta[coefficient] = 0.0f;
                }
                samplesRemaining = 0;
            }

            void setTargetCoefficients (const juce::IIRCoefficients& coefficients,
                                        int rampSamples) noexcept
            {
                samplesRemaining = juce::jmax (1, rampSamples);
                for (size_t coefficient = 0; coefficient < current.size(); ++coefficient)
                {
                    target[coefficient] = coefficients.coefficients[coefficient];
                    delta[coefficient] = (target[coefficient] - current[coefficient])
                                         / (float) samplesRemaining;
                }
            }

            float processSample (float input) noexcept
            {
                if (samplesRemaining > 0)
                {
                    for (size_t coefficient = 0; coefficient < current.size(); ++coefficient)
                        current[coefficient] += delta[coefficient];

                    if (--samplesRemaining == 0)
                        current = target;
                }

                const auto output = current[0] * input + z1;
                z1 = current[1] * input - current[3] * output + z2;
                z2 = current[2] * input - current[4] * output;
                return output;
            }

        private:
            std::array<float, 5> current { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            std::array<float, 5> target  { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            std::array<float, 5> delta   {};
            float z1 = 0.0f;
            float z2 = 0.0f;
            int samplesRemaining = 0;
        };

        static juce::IIRCoefficients makeIdentityCoefficients() noexcept
        {
            return { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 };
        }

        juce::IIRCoefficients makeBandCoefficients (int band, float gainDb) const noexcept
        {
            const auto frequency = (double) graphic_eq::frequenciesHz[(size_t) band];
            if (frequency >= sr * 0.45)
                return makeIdentityCoefficients();

            const auto linearGain = juce::Decibels::decibelsToGain (gainDb);

            // API 560-style proportional Q: broad around zero and progressively
            // narrower toward the parameter range limits.
            const auto absGainDb = (double) juce::jlimit (0.0f, 12.0f, std::abs (gainDb));
            const auto proportionalQ = 0.70 + (absGainDb / 12.0) * 3.50;

            return juce::IIRCoefficients::makePeakFilter (
                sr, frequency, proportionalQ, linearGain);
        }

        std::array<std::array<SmoothedBiquad, 2>,
                   graphic_eq::bandCount> filters;
        Gains curGain {};
        std::array<bool, graphic_eq::bandCount> parameterInitialised {};
        juce::SmoothedValue<float> bypassMix;
        double sr = 44100.0;
        int nCh = 2;
        int coefficientRampSamples = 882;
        bool enabledInitialised = false;
    };
}
