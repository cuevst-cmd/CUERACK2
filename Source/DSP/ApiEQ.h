#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cmath>

namespace cue::dsp
{
    // API 550B-inspired four-band parametric EQ: LF, LMF, HMF and HF, each with
    // its own frequency, gain and Q, and the outer two switchable to shelves.
    // Storage and coefficient work are fixed-capacity; setParams/process are
    // allocation- and lock-free. Each biquad ramps its coefficients so
    // automation and Character moves do not hot-swap a high-Q filter, and
    // bypass uses a short wet/dry ramp while the filters keep running to avoid
    // stale-state transients.
    //
    // Coefficients and state are double. A 30 Hz band at 44.1 kHz with the Q
    // wound up sits at a pole radius of ~0.9995, where single precision costs
    // both accuracy (a1 rounds within 2.4e-7 of -2, shifting the corner and the
    // Q) and headroom (the recursion amplifies float rounding by roughly
    // 1/(1-r), putting a noise floor near -84 dBFS into a mastering chain). The
    // formulas are the RBJ cookbook designs JUCE's makePeakFilter,
    // makeLowShelf and makeHighShelf use, so the voicing is unchanged.
    class ApiEQ
    {
    public:
        static constexpr int bandCount = 4;

        struct Band
        {
            float frequencyHz = 1000.0f;
            float gainDb      = 0.0f;
            float q           = 0.70f;
        };

        using Bands = std::array<Band, (size_t) bandCount>;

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

            current.fill ({});
            currentShape.fill (Shape::peak);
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

        // The outer bands become shelves on request; the inner two are always
        // peaks, as on the hardware.
        void setParams (const Bands& bands, bool lowShelf, bool highShelf) noexcept
        {
            for (int band = 0; band < bandCount; ++band)
            {
                const auto index = (size_t) band;
                const auto next = bands[index];
                const auto shape = band == 0 && lowShelf              ? Shape::lowShelf
                                 : band == bandCount - 1 && highShelf ? Shape::highShelf
                                                                     : Shape::peak;

                if (parameterInitialised[index]
                    && currentShape[index] == shape
                    && juce::approximatelyEqual (current[index].frequencyHz, next.frequencyHz)
                    && juce::approximatelyEqual (current[index].gainDb, next.gainDb)
                    && juce::approximatelyEqual (current[index].q, next.q))
                    continue;

                current[index] = next;
                currentShape[index] = shape;
                const auto coefficients = makeBandCoefficients (shape, next);

                if (! parameterInitialised[index])
                {
                    parameterInitialised[index] = true;
                    for (auto& filter : filters[index])
                        filter.setCoefficientsImmediately (coefficients);
                    continue;
                }

                for (auto& filter : filters[index])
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

                    for (int band = 0; band < bandCount; ++band)
                        wet = filters[(size_t) band][(size_t) channel].processSample (wet);

                    data[sample] = (float) ((double) dry + wetMix * (wet - (double) dry));
                }
            }
        }

    private:
        enum class Shape { peak, lowShelf, highShelf };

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

        // RBJ cookbook, normalised by a0. The frequency is clamped rather than
        // bypassed near Nyquist: a shelf parked at 20 kHz still has to tilt the
        // top octave at 44.1 kHz, where an identity filter would read as a
        // control that quietly stopped working.
        Coefficients makeBandCoefficients (Shape shape, const Band& band) const noexcept
        {
            const auto gainDb = (double) juce::jlimit (-24.0f, 24.0f, band.gainDb);
            if (std::abs (gainDb) < 1.0e-4)
                return makeIdentityCoefficients();

            const auto frequency = juce::jlimit (10.0, sr * 0.45, (double) band.frequencyHz);
            const auto q = (double) juce::jlimit (0.05f, 20.0f, band.q);

            const auto a = std::pow (10.0, gainDb / 40.0);
            const auto omega = juce::MathConstants<double>::twoPi * frequency / sr;
            const auto cosOmega = std::cos (omega);
            const auto alpha = 0.5 * std::sin (omega) / q;

            if (shape == Shape::peak)
            {
                const auto c2 = -2.0 * cosOmega;
                const auto alphaTimesA = alpha * a;
                const auto alphaOverA = alpha / a;
                const auto a0 = 1.0 + alphaOverA;

                return { (1.0 + alphaTimesA) / a0,
                         c2 / a0,
                         (1.0 - alphaTimesA) / a0,
                         c2 / a0,
                         (1.0 - alphaOverA) / a0 };
            }

            const auto twoSqrtAAlpha = 2.0 * std::sqrt (a) * alpha;
            const auto aPlus = a + 1.0;
            const auto aMinus = a - 1.0;

            if (shape == Shape::lowShelf)
            {
                const auto a0 = aPlus + aMinus * cosOmega + twoSqrtAAlpha;

                return { a * (aPlus - aMinus * cosOmega + twoSqrtAAlpha) / a0,
                         2.0 * a * (aMinus - aPlus * cosOmega) / a0,
                         a * (aPlus - aMinus * cosOmega - twoSqrtAAlpha) / a0,
                         -2.0 * (aMinus + aPlus * cosOmega) / a0,
                         (aPlus + aMinus * cosOmega - twoSqrtAAlpha) / a0 };
            }

            const auto a0 = aPlus - aMinus * cosOmega + twoSqrtAAlpha;

            return { a * (aPlus + aMinus * cosOmega + twoSqrtAAlpha) / a0,
                     -2.0 * a * (aMinus + aPlus * cosOmega) / a0,
                     a * (aPlus + aMinus * cosOmega - twoSqrtAAlpha) / a0,
                     2.0 * (aMinus - aPlus * cosOmega) / a0,
                     (aPlus - aMinus * cosOmega - twoSqrtAAlpha) / a0 };
        }

        std::array<std::array<SmoothedBiquad, 2>, (size_t) bandCount> filters;
        Bands current {};
        std::array<Shape, (size_t) bandCount> currentShape {};
        std::array<bool, (size_t) bandCount> parameterInitialised {};
        juce::SmoothedValue<float> bypassMix;
        double sr = 44100.0;
        int nCh = 2;
        int coefficientRampSamples = 882;
        bool enabledInitialised = false;
    };
}
