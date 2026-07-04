#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>
#include "IronStage.h"

namespace cue::dsp
{
    // ========================================================================
    // ApiLimiter — mastering-grade lookahead brickwall with 2520 drive.
    //
    // Topology: input gain -> IronStage (the "API flavour": the drive control
    // slams the 2520/transformer stage) -> 2 ms lookahead brickwall.
    //
    // The brickwall follows the standard mastering design (see Rudrich's
    // look-ahead limiter notes / Signalsmith's limiter article):
    //   - the audio is delayed by the lookahead
    //   - a sliding-window maximum (monotonic queue, O(1) per sample) sees
    //     every peak inside the lookahead horizon
    //   - the gain envelope attacks toward the needed reduction with a time
    //     constant of lookahead/5, so it lands before the peak plays
    //   - detection aims slightly below the ceiling and a final clamp at the
    //     true ceiling catches the residue: output NEVER exceeds ceiling
    //   - dual-stage release (fast + slow blend) for smooth, analog-feeling
    //     recovery without pumping
    //
    // Latency = getLatencySamples(); the processor reports it to the host and
    // routes audio through processBypassed() when the module is off so plugin
    // delay stays constant.
    // ========================================================================
    class ApiLimiter
    {
    public:
        //==================================================================
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sr = spec.sampleRate;

            iron.prepare (spec);
            iron.setAmount (0.32f);

            lookahead = juce::jmax (16, (int) std::round (sr * 0.002));   // 2 ms

            for (auto& d : delayLine)
                d.assign ((size_t) lookahead, 0.0f);

            const auto qCap = (size_t) lookahead + 1;
            maxQVal.assign (qCap, 0.0f);
            maxQIdx.assign (qCap, 0);

            aAtk = timeCoef ((float) lookahead / (float) sr / 5.0f);

            reset();
        }

        void reset()
        {
            for (auto& d : delayLine)
                std::fill (d.begin(), d.end(), 0.0f);

            qHead = qTail = 0;
            sampleCount = 0;
            writeIdx = 0;
            envFast = envSmooth = 1.0f;
            iron.reset();
            grDbAtomic.store (0.0f);
        }

        int getLatencySamples() const noexcept   { return lookahead; }

        //==================================================================
        void setParams (float gainDb, float ceilingDb, float releaseMs)
        {
            inGain  = juce::Decibels::decibelsToGain (gainDb);
            ceiling = juce::Decibels::decibelsToGain (ceilingDb);

            // detector aims ~0.15 dB under the ceiling; the final clamp at the
            // exact ceiling then only shaves the envelope's settling residue
            detCeiling = ceiling * 0.983f;

            const auto relSec = juce::jmax (1.0f, releaseMs) * 0.001f;
            aRelFast = timeCoef (relSec * 0.25f);
            aRelSlow = timeCoef (relSec);
        }

        //==================================================================
        // Module off: keep the delay running so host latency stays constant.
        void processBypassed (juce::AudioBuffer<float>& buffer)
        {
            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());

            for (int i = 0; i < n; ++i)
            {
                for (int ch = 0; ch < nCh; ++ch)
                {
                    auto* d = buffer.getWritePointer (ch);
                    auto& line = delayLine[(size_t) ch];
                    const auto delayed = line[(size_t) writeIdx];
                    line[(size_t) writeIdx] = d[i];
                    d[i] = delayed;
                }
                writeIdx = (writeIdx + 1) % lookahead;
            }

            envFast = envSmooth = 1.0f;   // relaxed while bypassed
        }

        void process (juce::AudioBuffer<float>& buffer)
        {
            const auto n   = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());

            buffer.applyGain (0, n, inGain);
            iron.process (buffer);

            auto* l = buffer.getWritePointer (0);
            auto* r = nCh > 1 ? buffer.getWritePointer (1) : nullptr;

            float minEnv = 1.0f;

            for (int i = 0; i < n; ++i)
            {
                // ---- feed the sliding-window maximum with the incoming peak
                const auto pk = juce::jmax (std::abs (l[i]),
                                            r != nullptr ? std::abs (r[i]) : 0.0f);
                pushPeak (pk);

                // ---- gain target from the loudest peak inside the horizon
                const auto winMax = maxQVal[qHead];
                const auto target = winMax > detCeiling
                                        ? detCeiling / juce::jmax (1.0e-9f, winMax)
                                        : 1.0f;

                // ---- envelope: fast attack (lands within the lookahead),
                //      dual-stage release, extra smoothing pole for cleanliness
                if (target < envFast)
                    envFast += aAtk * (target - envFast);
                else
                    envFast += (aRelFast * 0.35f + aRelSlow * 0.65f) * (target - envFast);

                envSmooth += juce::jmin (1.0f, aAtk * 1.6f) * (envFast - envSmooth);
                minEnv = juce::jmin (minEnv, envSmooth);

                // ---- delayed audio out, final clamp at the true ceiling
                const auto delayedL = delayLine[0][(size_t) writeIdx];
                delayLine[0][(size_t) writeIdx] = l[i];
                l[i] = juce::jlimit (-ceiling, ceiling, delayedL * envSmooth);

                if (r != nullptr)
                {
                    const auto delayedR = delayLine[1][(size_t) writeIdx];
                    delayLine[1][(size_t) writeIdx] = r[i];
                    r[i] = juce::jlimit (-ceiling, ceiling, delayedR * envSmooth);
                }

                writeIdx = (writeIdx + 1) % lookahead;
            }

            grDbAtomic.store (juce::Decibels::gainToDecibels (minEnv, -80.0f));
        }

        float getGainReductionDb() const noexcept   { return grDbAtomic.load(); }

    private:
        //==================================================================
        // Monotonic queue: O(1) amortised sliding maximum over `lookahead`.
        void pushPeak (float v) noexcept
        {
            const auto cap = (int) maxQVal.size();

            while (qTail != qHead && maxQVal[(size_t) ((qTail + cap - 1) % cap)] <= v)
                qTail = (qTail + cap - 1) % cap;                     // drop dominated peaks

            maxQVal[(size_t) qTail] = v;
            maxQIdx[(size_t) qTail] = sampleCount;
            qTail = (qTail + 1) % cap;

            if (maxQIdx[(size_t) qHead] <= sampleCount - lookahead)  // expire old front
                qHead = (qHead + 1) % cap;

            ++sampleCount;
        }

        float timeCoef (float seconds) const noexcept
        {
            return 1.0f - std::exp (-1.0f / ((float) sr * juce::jmax (1.0e-5f, seconds)));
        }

        //==================================================================
        IronStage iron;
        std::array<std::vector<float>, 2> delayLine;
        std::vector<float> maxQVal;
        std::vector<juce::int64> maxQIdx;

        double sr = 44100.0;
        int lookahead = 96, writeIdx = 0, qHead = 0, qTail = 0;
        juce::int64 sampleCount = 0;

        float inGain = 1.0f, ceiling = 1.0f, detCeiling = 0.983f;
        float aAtk = 0.1f, aRelFast = 0.01f, aRelSlow = 0.002f;
        float envFast = 1.0f, envSmooth = 1.0f;

        std::atomic<float> grDbAtomic { 0.0f };
    };
}
