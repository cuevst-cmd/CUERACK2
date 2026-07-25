#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "GraphicEQConstants.h"

#include <array>
#include <cmath>

namespace cue::dsp
{
    // Fixed-frequency ten-band graphic EQ. Storage and coefficient work are
    // fixed-capacity; setParams/process are allocation- and lock-free.
    class ApiEQ
    {
    public:
        using Gains = std::array<float, graphic_eq::bandCount>;

        void prepare (double sampleRate, int numChannels)
        {
            sr = sampleRate;
            nCh = juce::jmin (2, numChannels);
            for (auto& bandFilters : filters)
                for (auto& filter : bandFilters)
                    filter.reset();
            dirtyBands.fill (true);
        }

        void setParams (const Gains& gainDb)
        {
            auto needsUpdate = false;
            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                const auto nextGain = gainDb[(size_t) band];
                if (! juce::approximatelyEqual (curGain[(size_t) band], nextGain))
                {
                    if (std::abs (nextGain) < 0.05f
                        && std::abs (curGain[(size_t) band]) >= 0.05f)
                        for (auto& filter : filters[(size_t) band])
                            filter.reset();

                    curGain[(size_t) band] = nextGain;
                    dirtyBands[(size_t) band] = true;
                }
                needsUpdate = needsUpdate || dirtyBands[(size_t) band];
            }

            if (needsUpdate)
                updateCoefficients();
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto samples = buffer.getNumSamples();
            const auto channels = juce::jmin (nCh, buffer.getNumChannels());
            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                if (std::abs (curGain[(size_t) band]) < 0.05f)
                    continue;

                for (int channel = 0; channel < channels; ++channel)
                    filters[(size_t) band][(size_t) channel].processSamples (
                        buffer.getWritePointer (channel), samples);
            }
        }

    private:
        void updateCoefficients()
        {
            constexpr double octaveBandQ = 1.40;

            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                if (! dirtyBands[(size_t) band])
                    continue;

                const auto frequency = juce::jlimit (
                    20.0, juce::jmin (20000.0, sr * 0.45),
                    (double) graphic_eq::frequenciesHz[(size_t) band]);
                const auto linearGain = juce::Decibels::decibelsToGain (
                    curGain[(size_t) band]);
                const auto coefficients = juce::IIRCoefficients::makePeakFilter (
                    sr, frequency, octaveBandQ, linearGain);

                for (auto& filter : filters[(size_t) band])
                    filter.setCoefficients (coefficients);
                dirtyBands[(size_t) band] = false;
            }
        }

        std::array<std::array<juce::SingleThreadedIIRFilter, 2>,
                   graphic_eq::bandCount> filters;
        Gains curGain {};
        std::array<bool, graphic_eq::bandCount> dirtyBands {};
        double sr = 44100.0;
        int nCh = 2;
    };
}
