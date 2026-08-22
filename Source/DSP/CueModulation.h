#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>

namespace cue::dsp
{
    // ========================================================================
    // CueChorus / CueFlanger — thin wrappers over juce::dsp::Chorus with the
    // ranges voiced for each effect (long modulated delay = chorus, short
    // delay + feedback = flanger).
    // ========================================================================
    class CueChorus
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)   { chorus.prepare (spec); }
        void reset()                                        { chorus.reset(); }

        void setParams (float rateHz, float depth01, float delayMs, float feedback01, float mix01)
        {
            chorus.setRate (rateHz);
            chorus.setDepth (juce::jlimit (0.0f, 1.0f, depth01));
            chorus.setCentreDelay (juce::jlimit (5.0f, 30.0f, delayMs));
            chorus.setFeedback (juce::jlimit (-0.95f, 0.95f, feedback01));
            chorus.setMix (juce::jlimit (0.0f, 1.0f, mix01));
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            juce::dsp::AudioBlock<float> block (buffer);
            juce::dsp::ProcessContextReplacing<float> ctx (block);
            chorus.process (ctx);
        }

    private:
        juce::dsp::Chorus<float> chorus;
    };

    //==========================================================================
    class CueFlanger
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)   { flanger.prepare (spec); }
        void reset()                                        { flanger.reset(); }

        void setParams (float rateHz, float depth01, float feedback01, float mix01)
        {
            flanger.setRate (rateHz);
            flanger.setDepth (juce::jlimit (0.0f, 1.0f, depth01));
            flanger.setCentreDelay (3.0f);                       // classic flange zone
            flanger.setFeedback (juce::jlimit (-0.95f, 0.95f, feedback01));
            flanger.setMix (juce::jlimit (0.0f, 1.0f, mix01));
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            juce::dsp::AudioBlock<float> block (buffer);
            juce::dsp::ProcessContextReplacing<float> ctx (block);
            flanger.process (ctx);
        }

    private:
        juce::dsp::Chorus<float> flanger;
    };

    // ========================================================================
    // CueFlangus — multi-voice ensemble flanger: three modulated taps per
    // channel with LFO phases 120 degrees apart; SPREAD offsets the LFO phase
    // between channels for width. Lush, dimensional, and distinct from the
    // single-voice flanger.
    // ========================================================================
    class CueFlangus
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sr = spec.sampleRate;
            // +4 samples: the 3rd-order interpolator reads three samples past
            // the requested index.
            line.setMaximumDelayInSamples ((int) std::ceil (sr * 0.05) + 4);
            line.prepare (spec);

            for (auto* smoother : { &rateSmooth, &depthSmooth, &spreadSmooth, &mixSmooth })
            {
                smoother->reset (sr, 0.03);
                smoother->setCurrentAndTargetValue (smoother->getTargetValue());
            }
            reset();
        }

        void reset()
        {
            line.reset();
            phase = 0.0f;
        }

        void setParams (float rateHz, float depth01, float spread01, float mix01)
        {
            rateSmooth.setTargetValue   (juce::jlimit (0.05f, 3.0f, rateHz));
            depthSmooth.setTargetValue  (juce::jlimit (0.0f, 1.0f, depth01));
            spreadSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, spread01));
            mixSmooth.setTargetValue    (juce::jlimit (0.0f, 1.0f, mix01));
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());
            if (n <= 0 || nCh <= 0)
                return;

            const auto baseSamp = (float) (0.006 * sr);              // 6 ms centre
            const auto swingSamp = (float) (0.004 * sr);             // +/-4 ms swing

            for (int i = 0; i < n; ++i)
            {
                const auto rate   = rateSmooth.getNextValue();
                const auto depth  = depthSmooth.getNextValue();
                const auto spread = spreadSmooth.getNextValue();
                const auto mix    = mixSmooth.getNextValue();

                phase += juce::MathConstants<float>::twoPi * rate / (float) sr;
                if (phase > juce::MathConstants<float>::twoPi)
                    phase -= juce::MathConstants<float>::twoPi;

                const auto depSamp = depth * swingSamp;

                for (int ch = 0; ch < nCh; ++ch)
                {
                    auto* d = buffer.getWritePointer (ch);
                    const auto chPhase = phase + (float) ch * spread * juce::MathConstants<float>::halfPi;

                    line.pushSample (ch, d[i]);

                    auto wet = 0.0f;
                    for (int v = 0; v < 3; ++v)
                    {
                        const auto lfo = std::sin (chPhase + (float) v * (juce::MathConstants<float>::twoPi / 3.0f));
                        const auto tap = juce::jmax (1.0f, baseSamp + depSamp * lfo + (float) v * 1.7f);
                        wet += line.popSample (ch, tap, v == 2);     // advance on last tap
                    }
                    wet *= (1.0f / 3.0f);

                    d[i] = d[i] * (1.0f - mix) + wet * mix;
                }
            }
        }

    private:
        // Lagrange3rd: three taps sweeping continuously through fractional
        // delays. Linear interpolation puts a delay-dependent lowpass on each
        // voice, so the ensemble modulated in timbre as well as pitch and the
        // top end dulled at the sweep extremes.
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> line { 4800 };
        juce::SmoothedValue<float> rateSmooth { 0.4f }, depthSmooth { 0.5f },
                                   spreadSmooth { 0.7f }, mixSmooth { 0.5f };
        double sr = 44100.0;
        float phase = 0.0f;
    };
}
