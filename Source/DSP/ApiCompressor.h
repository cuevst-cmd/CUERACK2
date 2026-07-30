#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>

namespace cue::dsp
{
    // ========================================================================
    // DualTopologyCompressor -- stereo-linked bus compressor with independent
    // VCA and optical detector/envelope branches plus a transformer/tube wet
    // path. ApiCompressor and OptoTubeCompressor remain aliases at the bottom
    // so existing processor code, tests, sessions and automation keep their
    // public contract while the model behind it can evolve.
    //
    // The detector and gain computer retain the rack's established controls:
    // stepped ratio/attack, selectable knee and sidechain Thrust. API VCA uses
    // an RMS detector and a single fast recovery envelope. OPTO T4 uses a
    // peak detector and a dual-memory optical cell: short events recover from
    // the fast branch while sustained reduction charges a slower branch and
    // produces a long, program-dependent tail. Both branches run continuously
    // and the greater channel reduction controls both channels.
    //
    // The audio path uses two slope-normalised, asymmetrical tube stages with
    // first-order ADAA on the nonlinear residual.  This suppresses aliasing
    // without oversampling delay, so parallel MIX has no extra nonlinear-stage
    // latency and MIX=0 is the exact input.  The intentional analogue filters
    // still contribute their natural phase.  A complementary LF emphasis /
    // de-emphasis pair, slow supply sag, sample-rate-correct DC blocking and a
    // gentle ultrasonic roll-off provide the transformer/output-amplifier
    // behaviour.
    //
    // All storage and coefficients are fixed or prepared off the audio thread;
    // process() performs no allocation, locking or blocking work.
    // ========================================================================
    class DualTopologyCompressor
    {
    public:
        //==================================================================
        void prepare (const juce::dsp::ProcessSpec& spec)
        {
            sr = juce::jmax (1.0, spec.sampleRate);

            for (auto& t : thrustLow)   t.prepare (sr, 40.0, 400.0);
            for (auto& t : thrustHigh)  t.prepare (sr, 1600.0, 14000.0);

            for (int ch = 0; ch < 2; ++ch)
            {
                transformerPre[(size_t) ch].prepareLowShelf (sr, 105.0, 2.2);
                transformerDe[(size_t) ch].prepareLowShelf  (sr, 105.0, -2.2);
                voltageTube[(size_t) ch].prepare (1.35, 0.17);
                outputTube[(size_t) ch].prepare (1.72, -0.075);
                dcBlock[(size_t) ch].prepare (sr, 8.0);
                airFilter[(size_t) ch].prepare (sr, juce::jmin (25000.0, sr * 0.45));
            }

            rmsCoef       = timeCoef (0.005);
            sagAttackCoef = timeCoef (0.035);
            sagReleaseCoef = timeCoef (0.450);

            makeupSmooth.reset (sr, 0.03);
            mixSmooth.reset (sr, 0.03);
            bypassSmooth.reset (sr, 0.015);
            thresholdSmooth.reset (sr, 0.010);
            reductionSlopeSmooth.reset (sr, 0.010);
            kneeSmooth.reset (sr, 0.010);
            thrustSmooth.reset (sr, 0.020);
            modeSmooth.reset (sr, 0.030);
            makeupSmooth.setCurrentAndTargetValue (1.0f);
            mixSmooth.setCurrentAndTargetValue (1.0f);
            bypassSmooth.setCurrentAndTargetValue (1.0f);
            thresholdSmooth.setCurrentAndTargetValue (0.0);
            reductionSlopeSmooth.setCurrentAndTargetValue (2.0 / 3.0);
            kneeSmooth.setCurrentAndTargetValue (4.0);
            thrustSmooth.setCurrentAndTargetValue (0.0);
            modeSmooth.setCurrentAndTargetValue (0.0);
            parameterStateInitialised = false;
            bypassStateInitialised = false;

            reset();
        }

        void reset() noexcept
        {
            rmsState.fill (0.0);
            for (auto& t : thrustLow)  t.reset();
            for (auto& t : thrustHigh) t.reset();
            for (auto& f : transformerPre) f.reset();
            for (auto& f : transformerDe)  f.reset();
            for (auto& t : voltageTube) t.reset();
            for (auto& t : outputTube) t.reset();
            for (auto& f : dcBlock)    f.reset();
            for (auto& f : airFilter)  f.reset();

            vcaGrDb = optoFastGrDb = optoSlowGrDb = 0.0;
            sagState = 0.0;
            grDbAtomic.store (0.0f, std::memory_order_relaxed);
            effectiveGrDbAtomic.store (0.0f, std::memory_order_relaxed);
            grPeakDbAtomic.store (0.0f, std::memory_order_relaxed);
        }

        //==================================================================
        // Signature and parameter meanings intentionally match the original
        // compressor so host automation and rack presets remain valid.
        void setParams (float threshDb_, int ratioIdx, int attackIdx, float releaseSec,
                        int kneeIdx, int thrustIdx, bool optoMode,
                        float makeupDb, float mix01) noexcept
        {
            static constexpr double ratioReduction[7]
            {
                1.0 - 1.0 / 1.5, 1.0 - 1.0 / 2.0, 1.0 - 1.0 / 3.0,
                1.0 - 1.0 / 4.0, 1.0 - 1.0 / 6.0, 1.0 - 1.0 / 10.0, 1.0
            };
            static constexpr double attacksMs[7] { 0.03, 0.1, 0.3, 1.0, 3.0, 10.0, 30.0 };
            static constexpr double kneesDb[3] { 0.0, 4.0, 10.0 };

            const auto threshold = (double) threshDb_;
            const auto reductionSlope = ratioReduction[juce::jlimit (0, 6, ratioIdx)];
            const auto kneeDb = kneesDb[juce::jlimit (0, 2, kneeIdx)];
            const auto thrustPosition = (double) juce::jlimit (0, 2, thrustIdx);
            const auto optoAmount = optoMode ? 1.0 : 0.0;

            const auto attackSec = attacksMs[juce::jlimit (0, 6, attackIdx)] * 0.001;
            const auto release = juce::jmax (0.01, (double) releaseSec);

            attackCoef = timeCoef (attackSec);
            optoAttackCoef = timeCoef (juce::jmax (0.001, attackSec * 1.25));
            releaseCoef = timeCoef (release);

            // A slower memory branch charges only on sustained reduction.  It
            // still converges to the same static curve, so ratio calibration is
            // unchanged; on release its time grows with stored reduction.
            memoryAttackCoef = timeCoef (juce::jmax (0.018, attackSec * 7.0));
            memoryReleaseCoef = timeCoef (juce::jmax (0.12, release * 3.4));

            const auto makeupGain = juce::Decibels::decibelsToGain (makeupDb);
            const auto mix = juce::jlimit (0.0f, 1.0f, mix01);
            if (! parameterStateInitialised)
            {
                makeupSmooth.setCurrentAndTargetValue (makeupGain);
                mixSmooth.setCurrentAndTargetValue (mix);
                thresholdSmooth.setCurrentAndTargetValue (threshold);
                reductionSlopeSmooth.setCurrentAndTargetValue (reductionSlope);
                kneeSmooth.setCurrentAndTargetValue (kneeDb);
                thrustSmooth.setCurrentAndTargetValue (thrustPosition);
                modeSmooth.setCurrentAndTargetValue (optoAmount);
                parameterStateInitialised = true;
            }
            else
            {
                makeupSmooth.setTargetValue (makeupGain);
                mixSmooth.setTargetValue (mix);
                thresholdSmooth.setTargetValue (threshold);
                reductionSlopeSmooth.setTargetValue (reductionSlope);
                kneeSmooth.setTargetValue (kneeDb);
                thrustSmooth.setTargetValue (thrustPosition);
                modeSmooth.setTargetValue (optoAmount);
            }
        }

        void setEnabled (bool shouldBeEnabled) noexcept
        {
            const auto target = shouldBeEnabled ? 1.0f : 0.0f;
            if (! bypassStateInitialised)
            {
                bypassSmooth.setCurrentAndTargetValue (target);
                bypassStateInitialised = true;
            }
            else
            {
                bypassSmooth.setTargetValue (target);
            }
        }

        //==================================================================
        void process (juce::AudioBuffer<float>& buffer) noexcept
        {
            const auto n = buffer.getNumSamples();
            const auto nCh = juce::jmin (2, buffer.getNumChannels());
            if (n <= 0 || nCh <= 0)
                return;

            auto* left = buffer.getWritePointer (0);
            auto* right = nCh > 1 ? buffer.getWritePointer (1) : nullptr;
            double meterGrDb = vcaGrDb;
            double meterEffectiveGrDb = 0.0;
            double blockPeakGrDb = 0.0;

            for (int i = 0; i < n; ++i)
            {
                const auto dryL = left[i];
                const auto dryR = right != nullptr ? right[i] : dryL;
                const auto safeDryL = sanitiseForWetPath (dryL);
                const auto safeDryR = right != nullptr ? sanitiseForWetPath (dryR) : safeDryL;

                // The input transformer feeds the optical attenuator directly;
                // both valve stages live after gain reduction, like the
                // push-pull amplifier/output-transformer hardware topology.
                const auto preL = transformerPre[0].process (safeDryL);
                const auto preR = right != nullptr ? transformerPre[1].process (safeDryR) : preL;

                const auto thresholdDb = thresholdSmooth.getNextValue();
                const auto slope = reductionSlopeSmooth.getNextValue();
                const auto kneeDb = kneeSmooth.getNextValue();
                const auto thrustPosition = thrustSmooth.getNextValue();
                const auto optoAmount = modeSmooth.getNextValue();

                // Keep both detector and envelope branches warm. Switching
                // topology therefore crossfades between current states rather
                // than exposing a stale detector or recovery tail.
                const auto scInputL = thrust (0, preL, thrustPosition);
                const auto scInputR = thrust (1, preR, thrustPosition);

                rmsState[0] += rmsCoef * ((double) scInputL * scInputL - rmsState[0]);
                rmsState[1] += rmsCoef * ((double) scInputR * scInputR - rmsState[1]);

                const auto rmsDetectorDb = juce::jmax (
                    10.0 * std::log10 (rmsState[0] + 1.0e-20),
                    10.0 * std::log10 (rmsState[1] + 1.0e-20));
                const auto peakDetectorDb = juce::jmax (
                    juce::Decibels::gainToDecibels ((double) std::abs (scInputL), -120.0),
                    juce::Decibels::gainToDecibels ((double) std::abs (scInputR), -120.0))
                    - 3.0102999566;

                // Both curves retain the selected static ratio. The detector
                // and envelope topology provide the deliberate sonic contrast:
                // controlled RMS VCA action versus transient-sensitive,
                // program-dependent optical recovery.
                const auto vcaTargetGrDb = gainComputer (rmsDetectorDb, thresholdDb, slope, kneeDb);
                const auto optoTargetGrDb = gainComputer (peakDetectorDb, thresholdDb, slope, kneeDb);

                const auto vcaCoef = vcaTargetGrDb > vcaGrDb
                                       ? juce::jmin (1.0, attackCoef * (1.0 + 0.035 * vcaTargetGrDb))
                                       : releaseCoef;
                vcaGrDb += vcaCoef * (vcaTargetGrDb - vcaGrDb);

                const auto optoFastCoef = optoTargetGrDb > optoFastGrDb
                                            ? juce::jmin (1.0, optoAttackCoef * (1.0 + 0.035 * optoTargetGrDb))
                                            : releaseCoef;
                optoFastGrDb += optoFastCoef * (optoTargetGrDb - optoFastGrDb);

                const auto memoryCoef = optoTargetGrDb > optoSlowGrDb
                                          ? juce::jmin (1.0, memoryAttackCoef * (1.0 + 0.018 * optoTargetGrDb))
                                          : memoryReleaseCoef / (1.0 + 0.055 * optoSlowGrDb);
                optoSlowGrDb += memoryCoef * (optoTargetGrDb - optoSlowGrDb);

                const auto optoGrDb = juce::jmax (optoFastGrDb, optoSlowGrDb);
                const auto appliedGrDb = vcaGrDb + optoAmount * (optoGrDb - vcaGrDb);
                meterGrDb = appliedGrDb;
                const auto gain = juce::Decibels::decibelsToGain (-appliedGrDb);

                const auto makeup = (double) makeupSmooth.getNextValue();
                auto wetL = (double) preL * gain * makeup;
                auto wetR = (double) preR * gain * makeup;

                // A shared, slow supply state keeps stereo imaging stable.  It
                // is inactive around nominal level and gently compresses only
                // when the output amplifier is pushed.
                const auto sagTarget = juce::jmax (0.0, juce::jmax (std::abs (wetL), std::abs (wetR)) - 0.24);
                const auto sagCoef = sagTarget > sagState ? sagAttackCoef : sagReleaseCoef;
                sagState += sagCoef * (sagTarget - sagState);
                const auto sagDepth = vcaSagDepth + optoAmount * (optoSagDepth - vcaSagDepth);
                const auto sagGain = 1.0 / (1.0 + sagDepth * sagState);
                const auto voltageAmount = vcaVoltageTubeAmount
                                         + optoAmount * (optoVoltageTubeAmount - vcaVoltageTubeAmount);
                const auto outputAmount = vcaOutputTubeAmount
                                        + optoAmount * (optoOutputTubeAmount - vcaOutputTubeAmount);

                wetL = voltageTube[0].process ((float) (wetL * sagGain), voltageAmount);
                wetL = outputTube[0].process ((float) wetL, outputAmount);
                wetR = right != nullptr
                         ? voltageTube[1].process ((float) (wetR * sagGain), voltageAmount)
                         : wetL;
                if (right != nullptr)
                    wetR = outputTube[1].process ((float) wetR, outputAmount);

                wetL = dcBlock[0].process (airFilter[0].process (boundedLineOutput (
                           transformerDe[0].process ((float) wetL))));
                wetR = right != nullptr
                         ? dcBlock[1].process (airFilter[1].process (boundedLineOutput (
                               transformerDe[1].process ((float) wetR))))
                         : wetL;

                const auto mix = (double) mixSmooth.getNextValue();
                const auto power = (double) bypassSmooth.getNextValue();
                meterEffectiveGrDb = appliedGrDb * power;
                blockPeakGrDb = juce::jmax (blockPeakGrDb, meterEffectiveGrDb);
                const auto parallelL = (double) dryL + (wetL - (double) dryL) * mix;
                left[i] = (float) ((double) dryL + (parallelL - (double) dryL) * power);
                if (right != nullptr)
                {
                    const auto parallelR = (double) dryR + (wetR - (double) dryR) * mix;
                    right[i] = (float) ((double) dryR + (parallelR - (double) dryR) * power);
                }
            }

            // The UI applies its own mechanical needle damping, so publish the
            // actual gain-cell state at block end for diagnostics/tests.
            grDbAtomic.store ((float) -meterGrDb, std::memory_order_relaxed);
            effectiveGrDbAtomic.store ((float) -meterEffectiveGrDb, std::memory_order_relaxed);

            // The editor polls much more slowly than the audio callback. Hold
            // the strongest reduction until the message thread consumes it so
            // a short transient cannot disappear between two 60 Hz UI ticks.
            const auto blockPeak = (float) blockPeakGrDb;
            auto observedPeak = grPeakDbAtomic.load (std::memory_order_relaxed);
            // Validate the observation even when it is already larger. The UI
            // may exchange the accumulator to zero between load and CAS; an
            // early-out max loop could otherwise drop the next meter window.
            for (;;)
            {
                const auto desiredPeak = juce::jmax (observedPeak, blockPeak);
                if (grPeakDbAtomic.compare_exchange_weak (
                        observedPeak, desiredPeak, std::memory_order_relaxed,
                        std::memory_order_relaxed))
                    break;
            }
        }

        float getGainReductionDb() const noexcept
        {
            return grDbAtomic.load (std::memory_order_relaxed);
        }

        float consumeGainReductionPeakDb() noexcept
        {
            const auto heldPeak = -grPeakDbAtomic.exchange (0.0f, std::memory_order_relaxed);
            const auto latestEffective = effectiveGrDbAtomic.load (std::memory_order_relaxed);
            return juce::jmin (heldPeak, latestEffective);
        }

    private:
        //==================================================================
        // One-pole/one-zero tilt section.  Both sections run continuously so
        // changing the sidechain mode cannot expose stale filter state.
        struct TiltSection
        {
            void prepare (double sampleRate, double fz, double fp) noexcept
            {
                const auto wz = juce::MathConstants<double>::twoPi * fz;
                const auto wp = juce::MathConstants<double>::twoPi * fp;
                const auto k = 2.0 * sampleRate;
                const auto f1k = juce::MathConstants<double>::twoPi * 1000.0;
                const auto norm1k = std::sqrt ((f1k * f1k + wz * wz) / (f1k * f1k + wp * wp));
                const auto d = k + wp;

                b0 = ((k + wz) / d) / norm1k;
                b1 = ((wz - k) / d) / norm1k;
                a1 = (wp - k) / d;
                reset();
            }

            void reset() noexcept { x1 = y1 = 0.0; }

            float process (float x) noexcept
            {
                const auto y = b0 * (double) x + b1 * x1 - a1 * y1;
                x1 = x;
                y1 = y;
                return (float) y;
            }

            double b0 = 1.0, b1 = 0.0, a1 = 0.0, x1 = 0.0, y1 = 0.0;
        };

        // RBJ low shelf in transposed direct form II.  Coefficients are built
        // only in prepare(); the per-sample path is fixed arithmetic.
        struct Biquad
        {
            void prepareLowShelf (double sampleRate, double frequency, double gainDb) noexcept
            {
                const auto a = std::pow (10.0, gainDb / 40.0);
                const auto w = juce::MathConstants<double>::twoPi * frequency / sampleRate;
                const auto c = std::cos (w);
                const auto alpha = std::sin (w) * std::sqrt (2.0) * 0.5;
                const auto beta = 2.0 * std::sqrt (a) * alpha;

                const auto a0 = (a + 1.0) + (a - 1.0) * c + beta;
                b0 = a * ((a + 1.0) - (a - 1.0) * c + beta) / a0;
                b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * c) / a0;
                b2 = a * ((a + 1.0) - (a - 1.0) * c - beta) / a0;
                a1 = -2.0 * ((a - 1.0) + (a + 1.0) * c) / a0;
                a2 = ((a + 1.0) + (a - 1.0) * c - beta) / a0;
                reset();
            }

            void reset() noexcept { z1 = z2 = 0.0; }

            float process (float x) noexcept
            {
                const auto y = b0 * (double) x + z1;
                z1 = b1 * (double) x - a1 * y + z2;
                z2 = b2 * (double) x - a2 * y;
                return (float) y;
            }

            double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
            double z1 = 0.0, z2 = 0.0;
        };

        // First-order antiderivative antialiasing of an asymmetrical rational
        // tube curve.  Only the nonlinear residual is ADAA-filtered; the unity
        // small-signal path remains direct and therefore adds no latency.
        struct AdaaTube
        {
            void prepare (double newDrive, double newBias) noexcept
            {
                drive = juce::jmax (0.1, newDrive);
                bias = newBias;
                biasShape = softShape (bias);
                slopeAtZero = drive / std::pow (1.0 + bias * bias, 1.5);
                basePrimitive = std::sqrt (1.0 + bias * bias) / drive;
                reset();
            }

            void reset() noexcept
            {
                previousX = 0.0;
                previousPrimitive = primitive (0.0);
            }

            float process (float sample, double amount) noexcept
            {
                const auto x = (double) sample;
                const auto p = primitive (x);
                const auto dx = x - previousX;
                const auto nonlinear = std::abs (dx) > 1.0e-5
                                         ? (p - previousPrimitive) / dx
                                         : transfer (0.5 * (x + previousX));

                // Antiderivative of the identity is the arithmetic mean.
                // Subtracting it leaves only the antialiased nonlinear residue.
                const auto linearAdaa = 0.5 * (x + previousX);
                const auto y = x + amount * (nonlinear - linearAdaa);

                previousX = x;
                previousPrimitive = p;
                return (float) y;
            }

        private:
            static double softShape (double x) noexcept
            {
                return x / std::sqrt (1.0 + x * x);
            }

            double transfer (double x) const noexcept
            {
                return (softShape (drive * x + bias) - biasShape) / slopeAtZero;
            }

            double primitive (double x) const noexcept
            {
                const auto u = drive * x + bias;
                const auto rawIntegral = (std::sqrt (1.0 + u * u) / drive - basePrimitive)
                                       - biasShape * x;
                return rawIntegral / slopeAtZero;
            }

            double drive = 1.0, bias = 0.0, biasShape = 0.0;
            double slopeAtZero = 1.0, basePrimitive = 1.0;
            double previousX = 0.0, previousPrimitive = 0.0;
        };

        struct DcBlocker
        {
            void prepare (double sampleRate, double frequency) noexcept
            {
                coefficient = std::exp (-juce::MathConstants<double>::twoPi * frequency / sampleRate);
                reset();
            }

            void reset() noexcept { x1 = y1 = 0.0; }

            double process (float x) noexcept
            {
                const auto y = (double) x - x1 + coefficient * y1;
                x1 = x;
                y1 = y;
                return y;
            }

            double coefficient = 0.999, x1 = 0.0, y1 = 0.0;
        };

        struct OnePoleLowPass
        {
            void prepare (double sampleRate, double frequency) noexcept
            {
                coefficient = std::exp (-juce::MathConstants<double>::twoPi * frequency / sampleRate);
                reset();
            }

            void reset() noexcept { state = 0.0; }

            float process (float x) noexcept
            {
                state += (1.0 - coefficient) * ((double) x - state);
                return (float) state;
            }

            double coefficient = 0.0, state = 0.0;
        };

        float thrust (int ch, float x, double position) noexcept
        {
            const auto medium = thrustLow[(size_t) ch].process (x);
            const auto loud = thrustHigh[(size_t) ch].process (medium);
            if (position <= 1.0)
                return (float) ((double) x + position * ((double) medium - (double) x));
            return (float) ((double) medium + (position - 1.0) * ((double) loud - (double) medium));
        }

        static double gainComputer (double detectorDb, double thresholdDb,
                                    double reductionSlope, double kneeDb) noexcept
        {
            const auto over = detectorDb - thresholdDb;
            if (kneeDb <= 0.0)
                return over > 0.0 ? juce::jmin (48.0, reductionSlope * over) : 0.0;

            const auto halfKnee = kneeDb * 0.5;
            if (over <= -halfKnee)
                return 0.0;
            if (over >= halfKnee)
                return juce::jmin (48.0, reductionSlope * over);

            const auto kneePosition = over + halfKnee;
            return juce::jmin (48.0, reductionSlope * kneePosition * kneePosition
                                      / (2.0 * kneeDb));
        }

        double timeCoef (double seconds) const noexcept
        {
            return 1.0 - std::exp (-1.0 / (sr * juce::jmax (1.0e-6, seconds)));
        }

        static float boundedLineOutput (float sample) noexcept
        {
            // Normally inactive (about 0.07 dB at 0 dBFS), this final analogue
            // rail prevents pathological +24 dB makeup from becoming unbounded
            // when users place the rack limiter before the compressor.
            constexpr double rail = 8.0;
            const auto x = (double) sample;
            if (! std::isfinite (x))
                return 0.0f;
            const auto scaled = x / rail;
            return (float) (rail * scaled / std::sqrt (1.0 + scaled * scaled));
        }

        static float sanitiseForWetPath (float sample) noexcept
        {
            if (! std::isfinite (sample))
                return 0.0f;
            return juce::jlimit (-64.0f, 64.0f, sample);
        }

        //==================================================================
        static constexpr double vcaVoltageTubeAmount = 0.04;
        static constexpr double vcaOutputTubeAmount = 0.10;
        static constexpr double optoVoltageTubeAmount = 0.14;
        static constexpr double optoOutputTubeAmount = 0.34;
        static constexpr double vcaSagDepth = 0.015;
        static constexpr double optoSagDepth = 0.055;

        std::array<TiltSection, 2> thrustLow, thrustHigh;
        std::array<Biquad, 2> transformerPre, transformerDe;
        std::array<AdaaTube, 2> voltageTube, outputTube;
        std::array<DcBlocker, 2> dcBlock;
        std::array<OnePoleLowPass, 2> airFilter;
        std::array<double, 2> rmsState {};
        juce::SmoothedValue<float> makeupSmooth, mixSmooth, bypassSmooth;
        juce::SmoothedValue<double> thresholdSmooth, reductionSlopeSmooth, kneeSmooth;
        juce::SmoothedValue<double> thrustSmooth, modeSmooth;

        double sr = 44100.0;
        double rmsCoef = 0.01, attackCoef = 0.01, optoAttackCoef = 0.001, releaseCoef = 0.001;
        double memoryAttackCoef = 0.001, memoryReleaseCoef = 0.0001;
        double sagAttackCoef = 0.001, sagReleaseCoef = 0.0001;
        double vcaGrDb = 0.0, optoFastGrDb = 0.0, optoSlowGrDb = 0.0, sagState = 0.0;
        bool parameterStateInitialised = false, bypassStateInitialised = false;
        std::atomic<float> grDbAtomic { 0.0f };
        std::atomic<float> effectiveGrDbAtomic { 0.0f };
        std::atomic<float> grPeakDbAtomic { 0.0f };
    };

    // Source compatibility for the processor and existing offline harness.
    using OptoTubeCompressor = DualTopologyCompressor;
    using ApiCompressor = DualTopologyCompressor;
}
