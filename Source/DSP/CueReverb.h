#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>

namespace cue::dsp
{
    // ========================================================================
    // CueReverb — one continuously running FreeVerb tank with three wet-path
    // voicings. Keeping a single tank preserves its tail across mode changes;
    // tone and modulation transitions are smoothed without allocating in the
    // audio callback. The 3D mode is Dattorro-inspired, not a literal Dattorro
    // topology.
    // ========================================================================
    class CueReverb
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sampleRate = spec.sampleRate;
            reverb.setSampleRate (sampleRate);

            auto preparedSpec = spec;
            preparedBlockSize = juce::jmax (1, (int) spec.maximumBlockSize);
            preparedSpec.maximumBlockSize = (juce::uint32) preparedBlockSize;

            preDelayLine.setMaximumDelayInSamples ((int) std::ceil (sampleRate * 0.25));
            preDelayLine.prepare (preparedSpec);

            wetBuffer.setSize ((int) spec.numChannels, preparedBlockSize,
                               false, false, true);

            // A shallow modulation layer gives the 3D voicing a moving tail.
            // Chorus allocates only in prepare(); setMix() and process() are
            // allocation-free after this point.
            spatialModulation.setRate (0.18f);
            spatialModulation.setDepth (0.16f);
            spatialModulation.setCentreDelay (9.0f);
            spatialModulation.setFeedback (0.04f);
            spatialModulation.setMix (0.0f);
            spatialModulation.prepare (preparedSpec);

            for (size_t mode = 0; mode < modeProfiles.size(); ++mode)
                modeToneCoefficients[mode] = onePoleCoefficient (
                    modeProfiles[mode].toneCutoffHz, sampleRate);

            // Freeverb's comb bank integrates: at large room sizes the tank
            // slowly accumulates subsonic energy and DC that never decays
            // audibly but eats headroom in the master stage. A gentle 45 Hz
            // one-pole on the send keeps the tail clean without thinning it.
            sendHighPassCoefficient = onePoleCoefficient (45.0f, sampleRate);

            preDelaySamples.reset (sampleRate, 0.03);
            wetMix.reset (sampleRate, 0.02);
            toneCoefficient.reset (sampleRate, 0.05);
            highFrequencyGain.reset (sampleRate, 0.05);

            preDelaySamples.setCurrentAndTargetValue (0.0f);
            wetMix.setCurrentAndTargetValue (0.25f);
            toneCoefficient.setCurrentAndTargetValue (modeToneCoefficients[0]);
            highFrequencyGain.setCurrentAndTargetValue (modeProfiles[0].highFrequencyGain);
            reset();
        }

        void reset()
        {
            reverb.reset();
            preDelayLine.reset();
            spatialModulation.reset();
            toneLowState.fill (0.0f);
            sendLowState.fill (0.0f);

            preDelaySamples.setCurrentAndTargetValue (preDelaySamples.getTargetValue());
            wetMix.setCurrentAndTargetValue (wetMix.getTargetValue());
            toneCoefficient.setCurrentAndTargetValue (toneCoefficient.getTargetValue());
            highFrequencyGain.setCurrentAndTargetValue (highFrequencyGain.getTargetValue());
            hasReceivedParameters = false;
        }

        void setParams (float size01, float decaySec, float damp01,
                        float preDelayMs, float width01, float mix01, int mode)
        {
            const auto safeMode = juce::jlimit (0, (int) modeProfiles.size() - 1, mode);
            const auto& profile = modeProfiles[(size_t) safeMode];
            const auto decay01 = juce::jlimit (0.0f, 1.0f, (decaySec - 0.1f) / 14.9f);
            const auto baseRoomSize = 0.20f + 0.55f * decay01
                                               + 0.25f * juce::jlimit (0.0f, 1.0f, size01);

            juce::Reverb::Parameters p;
            p.roomSize = juce::jlimit (0.0f, 1.0f,
                                       baseRoomSize * profile.roomScale
                                         + profile.roomOffset);
            p.damping = juce::jlimit (0.0f, 1.0f,
                                      profile.dampingOffset
                                        + profile.dampingScale
                                            * juce::jlimit (0.0f, 1.0f, damp01));
            p.width = juce::jlimit (0.0f, 1.0f,
                                    juce::jlimit (0.0f, 1.0f, width01)
                                      * profile.widthScale);
            p.wetLevel   = 1.0f;
            p.dryLevel   = 0.0f;
            p.freezeMode = 0.0f;
            reverb.setParameters (p);

            const auto nextPreDelay = (float) (juce::jlimit (0.0f, 200.0f, preDelayMs)
                                                * 0.001 * sampleRate);
            const auto nextMix = juce::jlimit (0.0f, 1.0f, mix01);
            const auto nextToneCoefficient = modeToneCoefficients[(size_t) safeMode];

            if (! hasReceivedParameters)
            {
                // Restored sessions begin at their saved settings instead of
                // sweeping from the constructor defaults on the first block.
                preDelaySamples.setCurrentAndTargetValue (nextPreDelay);
                wetMix.setCurrentAndTargetValue (nextMix);
                toneCoefficient.setCurrentAndTargetValue (nextToneCoefficient);
                highFrequencyGain.setCurrentAndTargetValue (profile.highFrequencyGain);
                hasReceivedParameters = true;
            }
            else
            {
                preDelaySamples.setTargetValue (nextPreDelay);
                wetMix.setTargetValue (nextMix);
                toneCoefficient.setTargetValue (nextToneCoefficient);
                highFrequencyGain.setTargetValue (profile.highFrequencyGain);
            }

            spatialModulation.setMix (profile.modulationMix);
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto numSamples = buffer.getNumSamples();
            // Never index past the scratch buffer: a host may open with a
            // different channel count than prepare() was given.
            const auto numChannels = juce::jmin (2, buffer.getNumChannels(),
                                                 wetBuffer.getNumChannels());

            if (numSamples <= 0 || numChannels <= 0 || preparedBlockSize <= 0)
                return;

            // maximumBlockSize is only a strong host hint in JUCE. Chunking
            // prevents a buggy or unusual host block from overrunning either
            // our scratch buffer or Chorus's prepared internal buffer.
            for (int startSample = 0; startSample < numSamples; startSample += preparedBlockSize)
                processChunk (buffer, startSample,
                              juce::jmin (preparedBlockSize, numSamples - startSample),
                              numChannels);
        }

    private:
        void processChunk (juce::AudioBuffer<float>& buffer, int startSample,
                           int numSamples, int numChannels)
        {
            jassert (numSamples > 0 && numSamples <= wetBuffer.getNumSamples());

            std::array<const float*, 2> input {};
            std::array<float*, 2> output {};
            std::array<float*, 2> wet {};
            for (int channel = 0; channel < numChannels; ++channel)
            {
                input[(size_t) channel] = buffer.getReadPointer (channel, startSample);
                output[(size_t) channel] = buffer.getWritePointer (channel, startSample);
                wet[(size_t) channel] = wetBuffer.getWritePointer (channel);
            }

            // Wet path: smoothly varying, linearly interpolated pre-delay.
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto delaySamples = preDelaySamples.getNextValue();
                for (int channel = 0; channel < numChannels; ++channel)
                {
                    preDelayLine.pushSample (channel, input[(size_t) channel][sample]);
                    const auto delayed = preDelayLine.popSample (channel, delaySamples);

                    auto& low = sendLowState[(size_t) channel];
                    low += sendHighPassCoefficient * (delayed - low);
                    wet[(size_t) channel][sample] = delayed - low;
                }
            }

            if (numChannels > 1)
                reverb.processStereo (wet[0], wet[1], numSamples);
            else
                reverb.processMono (wet[0], numSamples);

            // A smoothed one-pole split supplies the plate colour. At a high
            // gain of 1.0 the recombination is mathematically transparent.
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto coefficient = toneCoefficient.getNextValue();
                const auto highGain = highFrequencyGain.getNextValue();

                for (int channel = 0; channel < numChannels; ++channel)
                {
                    const auto value = wet[(size_t) channel][sample];
                    auto& low = toneLowState[(size_t) channel];
                    low += coefficient * (value - low);
                    wet[(size_t) channel][sample] = low + highGain * (value - low);
                }
            }

            // Process only the active host block; wetBuffer retains the
            // maximum prepared size and may contain stale samples after it.
            auto wetBlock = juce::dsp::AudioBlock<float> (wetBuffer)
                                .getSubsetChannelBlock (0, (size_t) numChannels)
                                .getSubBlock (0, (size_t) numSamples);
            juce::dsp::ProcessContextReplacing<float> modulationContext (wetBlock);
            spatialModulation.process (modulationContext);

            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto mix = wetMix.getNextValue();
                for (int channel = 0; channel < numChannels; ++channel)
                    output[(size_t) channel][sample]
                        = output[(size_t) channel][sample] * (1.0f - mix)
                            + wet[(size_t) channel][sample] * mix;
            }
        }

        struct ModeProfile
        {
            float roomScale;
            float roomOffset;
            float dampingScale;
            float dampingOffset;
            float widthScale;
            float toneCutoffHz;
            float highFrequencyGain;
            float modulationMix;
        };

        // Bright retains the previous Reverb mapping. Warm absorbs more high
        // end and narrows the plate; 3D is larger, airier, and gently modulated.
        inline static constexpr std::array<ModeProfile, 3> modeProfiles
        {{
            { 1.00f, 0.00f, 0.90f, 0.05f, 1.00f, 12000.0f, 1.00f, 0.00f },
            { 0.96f, 0.04f, 0.66f, 0.32f, 0.84f,  5200.0f, 0.35f, 0.00f },
            { 0.94f, 0.08f, 0.68f, 0.10f, 1.00f,  9000.0f, 0.72f, 0.24f }
        }};

        static float onePoleCoefficient (float cutoffHz, double rate) noexcept
        {
            const auto safeCutoff = juce::jlimit (20.0, rate * 0.45, (double) cutoffHz);
            return (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi
                                            * safeCutoff / rate));
        }

        juce::Reverb reverb;
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear>
            preDelayLine { 48000 };
        juce::dsp::Chorus<float> spatialModulation;
        juce::AudioBuffer<float> wetBuffer;

        std::array<float, 3> modeToneCoefficients {};
        std::array<float, 2> toneLowState {}, sendLowState {};
        float sendHighPassCoefficient = 0.006f;
        juce::SmoothedValue<float> preDelaySamples;
        juce::SmoothedValue<float> wetMix;
        juce::SmoothedValue<float> toneCoefficient;
        juce::SmoothedValue<float> highFrequencyGain;

        double sampleRate = 44100.0;
        int preparedBlockSize = 0;
        bool hasReceivedParameters = false;
    };
}
