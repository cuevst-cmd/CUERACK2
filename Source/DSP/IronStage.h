#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

namespace cue::dsp
{
    // ========================================================================
    // IronStage — the shared "API" output stage.
    //
    // Models the 2520 discrete op-amp + output transformer character
    // (see docs/API_SOUND_RESEARCH.md):
    //   1. low-shelf pre-emphasis so lows hit the nonlinearity first
    //      (transformer core saturates earlier at low frequencies)
    //   2. 2x-oversampled waveshaper: odd harmonics (tanh, slope-normalised)
    //      plus a touch of even-order asymmetry
    //   3. inverse shelf de-emphasis, then a DC blocker (the x^2 term
    //      generates DC)
    //
    // The oversampler runs with integer latency and is *always* engaged once
    // prepared, so getLatencySamples() is a constant every owner can rely on
    // to align a parallel dry path.  The blend amount is smoothed: it tracks
    // a live DRIVE knob, and stepping `k` per block puts a step of
    // k * (sat - x) into the output.
    // ========================================================================
    class IronStage
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            numChannels = juce::jmax (1, (int) spec.numChannels);
            oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
                              (size_t) numChannels, 1,
                              juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
                              true, true);
            oversampler->initProcessing (spec.maximumBlockSize);
            latencySamples = juce::roundToInt (oversampler->getLatencyInSamples());

            preEmph.resize ((size_t) numChannels);
            deEmph.resize ((size_t) numChannels);
            dcX.assign ((size_t) numChannels, 0.0f);
            dcY.assign ((size_t) numChannels, 0.0f);

            // One-pole DC blocker at a fixed ~10 Hz.  The old hard-coded 0.995
            // was a 35 Hz corner at 44.1 kHz but a 76 Hz corner at 96 kHz and
            // 153 Hz at 192 kHz, so the whole rack lost low end as the session
            // sample rate went up.
            dcCoefficient = (float) std::exp (-juce::MathConstants<double>::twoPi
                                              * 10.0 / juce::jmax (1.0, spec.sampleRate));

            for (auto& f : preEmph)
                f.setCoefficients (juce::IIRCoefficients::makeLowShelf (
                    spec.sampleRate, 130.0, 0.707, juce::Decibels::decibelsToGain (3.5f)));
            for (auto& f : deEmph)
                f.setCoefficients (juce::IIRCoefficients::makeLowShelf (
                    spec.sampleRate, 130.0, 0.707, juce::Decibels::decibelsToGain (-3.5f)));

            amountSmooth.reset (spec.sampleRate, 0.02);
            amountSmooth.setCurrentAndTargetValue (amountSmooth.getTargetValue());

            reset();
        }

        void reset()
        {
            if (oversampler != nullptr)
                oversampler->reset();
            for (auto& f : preEmph)  f.reset();
            for (auto& f : deEmph)   f.reset();
            std::fill (dcX.begin(), dcX.end(), 0.0f);
            std::fill (dcY.begin(), dcY.end(), 0.0f);
            amountSmooth.setCurrentAndTargetValue (amountSmooth.getTargetValue());
        }

        void setAmount (float newAmount)
        {
            amountSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, newAmount));
        }

        // Constant for the lifetime of a prepare(); owners with a parallel dry
        // path must delay it by this much to stay phase-aligned.
        int getLatencySamples() const noexcept   { return latencySamples; }

        void process (juce::AudioBuffer<float>& buffer)
        {
            if (oversampler == nullptr)
                return;

            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (numChannels, buffer.getNumChannels());
            if (n <= 0 || nCh <= 0)
                return;

            for (int ch = 0; ch < nCh; ++ch)
                preEmph[(size_t) ch].processSamples (buffer.getWritePointer (ch), n);

            // The oversampler owns exactly numChannels; a host handing us more
            // would walk off the end of its internal channel array.
            juce::dsp::AudioBlock<float> block
                = juce::dsp::AudioBlock<float> (buffer).getSubsetChannelBlock (0, (size_t) nCh);
            auto upBlock = oversampler->processSamplesUp (block);

            // Blend shaper: y = x + k*(tanh(x) + even*x^2 - x).
            // Unity small-signal gain (bypass-honest for mastering), harmonic
            // content scales with `amount`, and no hidden hard cap below the
            // downstream limiter ceiling — the saturator colours, the
            // brickwall protects.
            //
            // `k` is ramped across the block at the oversampled rate so a
            // moving DRIVE knob cannot step the harmonic level.
            const auto upSamples = upBlock.getNumSamples();
            const auto kStart = amountSmooth.getCurrentValue();
            const auto kEnd   = amountSmooth.skip (n);
            const auto kStep  = upSamples > 0 ? (kEnd - kStart) / (float) upSamples : 0.0f;

            for (size_t ch = 0; ch < upBlock.getNumChannels(); ++ch)
            {
                auto* d = upBlock.getChannelPointer (ch);
                auto k = kStart;
                for (size_t i = 0; i < upSamples; ++i, k += kStep)
                {
                    const auto x   = d[i];
                    const auto sat = std::tanh (x) + 0.05f * k * x * x;
                    d[i] = x + k * (sat - x);
                }
            }

            oversampler->processSamplesDown (block);

            for (int ch = 0; ch < nCh; ++ch)
            {
                deEmph[(size_t) ch].processSamples (buffer.getWritePointer (ch), n);

                // DC blocker (~10 Hz at any sample rate)
                auto* d  = buffer.getWritePointer (ch);
                auto& x1 = dcX[(size_t) ch];
                auto& y1 = dcY[(size_t) ch];
                for (int i = 0; i < n; ++i)
                {
                    const auto x = d[i];
                    y1   = x - x1 + dcCoefficient * y1;
                    x1   = x;
                    d[i] = y1;
                }
            }
        }

    private:
        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
        std::vector<juce::SingleThreadedIIRFilter> preEmph, deEmph;
        std::vector<float> dcX, dcY;
        juce::SmoothedValue<float> amountSmooth { 0.25f };
        int numChannels = 2;
        int latencySamples = 0;
        float dcCoefficient = 0.9986f;
    };
}
