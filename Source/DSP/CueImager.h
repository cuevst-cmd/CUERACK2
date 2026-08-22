#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

namespace cue::dsp
{
    // ========================================================================
    // CueImager — mid/side stereo width with optional bass-mono:
    // below the crossover the side signal is removed (high-passed), keeping
    // the low end centred and tight.
    // ========================================================================
    class CueImager
    {
    public:
        void prepare (double sampleRate, int numChannels)
        {
            sr  = sampleRate;
            nCh = numChannels;
            widthSmooth.reset (sr, 0.05);
            widthSmooth.setCurrentAndTargetValue (1.0f);
            panSmooth.reset (sr, 0.05);
            panSmooth.setCurrentAndTargetValue (0.0f);
            bassMonoSmooth.reset (sr, 0.03);
            bassMonoSmooth.setCurrentAndTargetValue (0.0f);
            sideHP.reset();
            curXover = -1.0f;
        }

        void setParams (float width01to2, bool bassMono_, float xoverHz, float panMinus1To1)
        {
            widthSmooth.setTargetValue (juce::jlimit (0.0f, 2.0f, width01to2));
            panSmooth.setTargetValue (juce::jlimit (-1.0f, 1.0f, panMinus1To1));
            // Crossfaded, not switched: flipping BASS MONO subtracts the whole
            // low band from the side signal in one sample, which is a click
            // exactly as loud as the bass content.
            bassMonoSmooth.setTargetValue (bassMono_ ? 1.0f : 0.0f);

            if (! juce::approximatelyEqual (curXover, xoverHz))
            {
                curXover = xoverHz;
                sideHP.setCoefficients (juce::IIRCoefficients::makeHighPass (
                    sr, juce::jlimit (40.0, 600.0, (double) xoverHz), 0.707));
            }
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            if (buffer.getNumChannels() < 2)
                return;                                  // nothing to widen in mono

            const auto n = buffer.getNumSamples();
            auto* l = buffer.getWritePointer (0);
            auto* r = buffer.getWritePointer (1);

            for (int i = 0; i < n; ++i)
            {
                const auto width = widthSmooth.getNextValue();
                const auto pan = panSmooth.getNextValue();

                auto mid  = 0.5f * (l[i] + r[i]);
                auto side = 0.5f * (l[i] - r[i]);

                // The filter runs continuously so the crossfade never exposes
                // stale state, and so re-enabling BASS MONO is instant.
                const auto monoAmount = bassMonoSmooth.getNextValue();
                const auto sideHighPassed = sideHP.processSingleSampleRaw (side);
                side += monoAmount * (sideHighPassed - side);

                side *= width;

                // Stereo balance law: centre is unity, while either extreme
                // smoothly attenuates the opposite channel without a +3 dB
                // centre boost.
                const auto leftGain = pan > 0.0f
                                        ? std::cos (pan * juce::MathConstants<float>::halfPi)
                                        : 1.0f;
                const auto rightGain = pan < 0.0f
                                         ? std::cos (-pan * juce::MathConstants<float>::halfPi)
                                         : 1.0f;

                l[i] = (mid + side) * leftGain;
                r[i] = (mid - side) * rightGain;
            }
        }

    private:
        juce::SingleThreadedIIRFilter sideHP;
        juce::SmoothedValue<float> widthSmooth, panSmooth, bassMonoSmooth;
        double sr = 44100.0;
        int nCh = 2;
        float curXover = -1.0f;
    };
}
