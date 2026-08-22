#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace cue::dsp
{
    // ========================================================================
    // CueSaturation — valve/iron colour stage.
    //
    // Signal path: one-pole tone tilt -> DRIVE -> 2x oversampled waveshaper
    // with first-order antiderivative antialiasing (ADAA) -> makeup -> DC
    // block -> parallel MIX against a latency-aligned dry.
    //
    // Driving a plain tanh 18-24 dB hard at 44.1 kHz folds most of the
    // harmonic series back into the audible band as inharmonic hash: the
    // original single-rate shaper measured only -25 to -31 dB of alias energy
    // relative to signal. ADAA and 2x together bring that to roughly -60 dB,
    // which is where a colour stage stops sounding gritty and starts sounding
    // like gain.
    //
    // The oversampler's latency is reported by getLatencySamples() and the dry
    // path is delayed to match, so MIX blends rather than comb-filters.
    // All storage is fixed and prepared off the audio thread; process()
    // performs no allocation, locking, or coefficient construction.
    // ========================================================================
    class CueSaturation
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sampleRate = juce::jmax (1.0, spec.sampleRate);
            maximumBlockSize = juce::jmax (1, (int) spec.maximumBlockSize);
            preparedChannels = juce::jmax (1, (int) spec.numChannels);

            toneCoefficient = 1.0f - std::exp (
                -juce::MathConstants<float>::twoPi * 1200.0f / (float) sampleRate);
            dcCoefficient = std::exp (
                -juce::MathConstants<float>::twoPi * 10.0f / (float) sampleRate);

            oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
                              (size_t) preparedChannels, 1,
                              juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
                              true, true);
            oversampler->initProcessing ((size_t) maximumBlockSize);
            latencySamples = juce::roundToInt (oversampler->getLatencyInSamples());

            dryBuffer.setSize (preparedChannels, maximumBlockSize);
            for (auto& line : dryDelay)
                line.assign ((size_t) juce::jmax (1, latencySamples), 0.0f);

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
            if (oversampler != nullptr)
                oversampler->reset();
            lowState.fill (0.0f);
            dcX.fill (0.0f);
            dcY.fill (0.0f);
            previousX.fill (0.0);
            for (size_t channel = 0; channel < previousPrimitive.size(); ++channel)
                previousPrimitive[channel] = primitive (0.0, mode);
            shapedMode = mode;
            for (auto& line : dryDelay)
                std::fill (line.begin(), line.end(), 0.0f);
            dryDelayWrite = 0;
        }

        int getLatencySamples() const noexcept   { return latencySamples; }

        // Keeps the module's delay in the chain while it is switched off, so
        // the rack's reported latency never changes with the SAT button.
        void processBypassed (juce::AudioBuffer<float>& buffer) noexcept
        {
            delayThroughDryLine (buffer, juce::jmin (2, buffer.getNumChannels(),
                                                     preparedChannels));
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
            const auto samples = buffer.getNumSamples();
            const auto channels = juce::jmin (2, buffer.getNumChannels(),
                                              preparedChannels);
            if (samples <= 0 || channels <= 0 || oversampler == nullptr)
                return;

            // maximumBlockSize is only a hint in JUCE; chunk so an oversized
            // host block cannot overrun the oversampler's internal storage.
            for (int start = 0; start < samples; start += maximumBlockSize)
            {
                juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(),
                                                buffer.getNumChannels(), start,
                                                juce::jmin (maximumBlockSize, samples - start));
                processChunk (chunk, channels);
            }
        }

    private:
        void processChunk (juce::AudioBuffer<float>& buffer, int channels) noexcept
        {
            const auto samples = buffer.getNumSamples();

            // A new curve invalidates the stored antiderivative, not the
            // stored input: re-evaluate it so the first sample after a MODE
            // change is a valid difference quotient rather than a click.
            if (mode != shapedMode)
            {
                for (size_t channel = 0; channel < previousPrimitive.size(); ++channel)
                    previousPrimitive[channel] = primitive (previousX[channel], mode);
                shapedMode = mode;
            }
            const auto activeMode = mode;

            dryBuffer.makeCopyOf (buffer, true);

            // ---- latency-aligned dry tap, then tone tilt + DRIVE -----------
            {
                juce::AudioBuffer<float> dryView (dryBuffer.getArrayOfWritePointers(),
                                                  dryBuffer.getNumChannels(), 0, samples);
                delayThroughDryLine (dryView, channels);
            }

            for (int sample = 0; sample < samples; ++sample)
            {
                const auto inputGain = driveGain.getNextValue();
                const auto lowBandGain = lowGain.getNextValue();
                const auto highBandGain = highGain.getNextValue();

                for (int channel = 0; channel < channels; ++channel)
                {
                    auto* data = buffer.getWritePointer (channel);
                    auto& low = lowState[(size_t) channel];
                    const auto input = data[sample];
                    low += toneCoefficient * (input - low);
                    data[sample] = (low * lowBandGain + (input - low) * highBandGain)
                                     * inputGain;
                }
            }

            // ---- oversampled, antialiased waveshaper -----------------------
            auto block = juce::dsp::AudioBlock<float> (buffer)
                             .getSubsetChannelBlock (0, (size_t) channels);
            auto upBlock = oversampler->processSamplesUp (block);

            for (size_t channel = 0; channel < upBlock.getNumChannels(); ++channel)
            {
                auto* data = upBlock.getChannelPointer (channel);
                for (size_t i = 0; i < upBlock.getNumSamples(); ++i)
                    data[i] = (float) shape ((double) data[i], channel, activeMode);
            }

            oversampler->processSamplesDown (block);

            // ---- makeup, DC block, parallel MIX ----------------------------
            for (int sample = 0; sample < samples; ++sample)
            {
                const auto outputGain = makeupGain.getNextValue();
                const auto wetMix = mix.getNextValue();

                for (int channel = 0; channel < channels; ++channel)
                {
                    auto* data = buffer.getWritePointer (channel);
                    const auto wet = data[sample] * outputGain;

                    auto& previousDcX = dcX[(size_t) channel];
                    auto& previousDcY = dcY[(size_t) channel];
                    previousDcY = wet - previousDcX + dcCoefficient * previousDcY;
                    previousDcX = wet;

                    const auto dry = dryBuffer.getSample (channel, sample);
                    data[sample] = dry + wetMix * (previousDcY - dry);
                }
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

        // ---- the three curves, their antiderivatives, and the ADAA kernel --
        static constexpr double triodeBias = 0.18;

        static double lnCosh (double x) noexcept
        {
            // |x| + log1p(exp(-2|x|)) - ln2: exact for small x, overflow-free
            // for large x (plain log(cosh(x)) blows up past ~710).
            const auto a = std::abs (x);
            return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453;
        }

        static double transfer (double x, int shaperMode) noexcept
        {
            if (shaperMode == 0)   // triode: asymmetric, even-order emphasis
            {
                const auto biasShape = std::tanh (triodeBias);
                const auto slope = 1.0 - biasShape * biasShape;
                return (std::tanh (x + triodeBias) - biasShape) / slope;
            }
            if (shaperMode == 1)   // pentode: firmer, odd-order emphasis
                return std::tanh (1.45 * x) / 1.45;

            // iron core: round transformer-style saturation
            return x / std::sqrt (1.0 + x * x) + 0.025 * x * x / (1.0 + x * x);
        }

        static double primitive (double x, int shaperMode) noexcept
        {
            if (shaperMode == 0)
            {
                const auto biasShape = std::tanh (triodeBias);
                const auto slope = 1.0 - biasShape * biasShape;
                return (lnCosh (x + triodeBias) - lnCosh (triodeBias) - biasShape * x) / slope;
            }
            if (shaperMode == 1)
                return lnCosh (1.45 * x) / (1.45 * 1.45);

            return std::sqrt (1.0 + x * x) - 1.0 + 0.025 * (x - std::atan (x));
        }

        double shape (double x, size_t channel, int shaperMode) noexcept
        {
            const auto p = primitive (x, shaperMode);
            const auto dx = x - previousX[channel];

            // The difference quotient is ill-conditioned once dx approaches
            // the precision floor; fall back to the midpoint of the curve,
            // which is what the quotient converges to.
            const auto y = std::abs (dx) > 1.0e-6
                             ? (p - previousPrimitive[channel]) / dx
                             : transfer (0.5 * (x + previousX[channel]), shaperMode);

            previousX[channel] = x;
            previousPrimitive[channel] = p;
            return y;
        }

        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
        juce::AudioBuffer<float> dryBuffer;
        std::array<std::vector<float>, 2> dryDelay;
        juce::SmoothedValue<float> driveGain, makeupGain, lowGain, highGain, mix;
        std::array<float, 2> lowState {}, dcX {}, dcY {};
        std::array<double, 2> previousX {}, previousPrimitive {};
        double sampleRate = 44100.0;
        int maximumBlockSize = 512, preparedChannels = 2;
        int latencySamples = 0, dryDelayWrite = 0;
        float toneCoefficient = 0.15f;
        float dcCoefficient = 0.998f;
        int mode = 0;
        int shapedMode = 0;
    };
}
