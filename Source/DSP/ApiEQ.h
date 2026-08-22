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
    //
    // Coefficients and state are double. The 31.5 Hz band at 44.1 kHz with the
    // proportional Q wound up sits at a pole radius of ~0.9995, where single
    // precision costs both accuracy (a1 rounds within 2.4e-7 of -2, shifting
    // the corner and the Q) and headroom (the recursion amplifies float
    // rounding by roughly 1/(1-r), putting a noise floor near -84 dBFS into a
    // mastering chain). The formulas are the same RBJ peaking design JUCE's
    // makePeakFilter uses, so the voicing is unchanged.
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
                    auto wet = (double) dry;

                    for (int band = 0; band < graphic_eq::bandCount; ++band)
                        wet = filters[(size_t) band][(size_t) channel].processSample (wet);

                    data[sample] = (float) ((double) dry + wetMix * (wet - (double) dry));
                }
            }
        }

    private:
        using Coefficients = std::array<double, 5>;   // b0, b1, b2, a1, a2 (a0 = 1)

        class SmoothedBiquad
        {
        public:
            void reset() noexcept
            {
                z1 = 0.0f;
                z2 = 0.0f;
            }

            void setCoefficientsImmediately (const Coefficients& coefficients) noexcept
            {
                current = coefficients;
                target = coefficients;
                delta.fill (0.0);
                samplesRemaining = 0;
            }

            void setTargetCoefficients (const Coefficients& coefficients,
                                        int rampSamples) noexcept
            {
                samplesRemaining = juce::jmax (1, rampSamples);
                for (size_t coefficient = 0; coefficient < current.size(); ++coefficient)
                {
                    target[coefficient] = coefficients[coefficient];
                    delta[coefficient] = (target[coefficient] - current[coefficient])
                                         / (double) samplesRemaining;
                }
            }

            double processSample (double input) noexcept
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
            Coefficients current { 1.0, 0.0, 0.0, 0.0, 0.0 };
            Coefficients target  { 1.0, 0.0, 0.0, 0.0, 0.0 };
            Coefficients delta   {};
            double z1 = 0.0;
            double z2 = 0.0;
            int samplesRemaining = 0;
        };

        static Coefficients makeIdentityCoefficients() noexcept
        {
            return { 1.0, 0.0, 0.0, 0.0, 0.0 };
        }

        // RBJ peaking EQ, normalised by a0. Same design as
        // juce::IIRCoefficients::makePeakFilter, evaluated and stored in double.
        Coefficients makeBandCoefficients (int band, float gainDb) const noexcept
        {
            const auto frequency = (double) graphic_eq::frequenciesHz[(size_t) band];
            if (frequency >= sr * 0.45)
                return makeIdentityCoefficients();

            // API 560-style proportional Q: broad around zero and progressively
            // narrower toward the parameter range limits.
            const auto absGainDb = (double) juce::jlimit (0.0f, 12.0f, std::abs (gainDb));
            const auto proportionalQ = 0.70 + (absGainDb / 12.0) * 3.50;

            const auto a = std::pow (10.0, (double) gainDb / 40.0);
            const auto omega = juce::MathConstants<double>::twoPi
                                 * juce::jmax (frequency, 2.0) / sr;
            const auto alpha = 0.5 * std::sin (omega) / proportionalQ;
            const auto c2 = -2.0 * std::cos (omega);
            const auto alphaTimesA = alpha * a;
            const auto alphaOverA = alpha / a;
            const auto a0 = 1.0 + alphaOverA;

            return { (1.0 + alphaTimesA) / a0,
                     c2 / a0,
                     (1.0 - alphaTimesA) / a0,
                     c2 / a0,
                     (1.0 - alphaOverA) / a0 };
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
