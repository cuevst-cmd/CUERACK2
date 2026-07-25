#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <array>
#include <cmath>

namespace cue
{
    namespace modulation_card_layout
    {
        inline juce::Rectangle<int> interpolate (juce::Rectangle<int> from,
                                                  juce::Rectangle<int> to,
                                                  float amount)
        {
            const auto mix = [amount] (int a, int b)
            {
                return juce::roundToInt ((float) a + ((float) b - (float) a) * amount);
            };
            return { mix (from.getX(), to.getX()), mix (from.getY(), to.getY()),
                     mix (from.getWidth(), to.getWidth()),
                     mix (from.getHeight(), to.getHeight()) };
        }

        inline juce::Rectangle<int> gridCell (juce::Rectangle<int> grid, int column,
                                               int row, int columns, int rows)
        {
            const auto left = grid.getX() + grid.getWidth() * column / columns;
            const auto right = grid.getX() + grid.getWidth() * (column + 1) / columns;
            const auto top = grid.getY() + grid.getHeight() * row / rows;
            const auto bottom = grid.getY() + grid.getHeight() * (row + 1) / rows;
            return { left, top, right - left, bottom - top };
        }
    }

    // ========================================================================
    // ModViz — animated visual shared by the modulation trio.
    //   CHORUS : two drifting sine voices separating/overlapping (RATE =
    //            drift speed, DEPTH = voice separation, MIX = intensity)
    //   FLANGER: a sweeping comb — teeth sharpen with FEEDBACK, slide with
    //            RATE, sweep width follows DEPTH
    //   FLANGUS: three phase-spread voices fanning apart with SPREAD
    // ========================================================================
    class ModViz final : public juce::Component,
                         private juce::Timer
    {
    public:
        enum class Kind { chorus, flanger, flangus };

        ModViz (juce::AudioProcessorValueTreeState& s, Kind k, juce::Colour c)
            : apvts (s), kind (k), colour (c)
        {
            setInterceptsMouseClicks (false, false);
            startTimerHz (24);
        }

        void visibilityChanged() override
        {
            if (isShowing())
                startTimerHz (24);
            else
                stopTimer();
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (1.0f);
            if (b.getWidth() < 70.0f || b.getHeight() < 30.0f)
                return;

            if (kind == Kind::chorus)
                drawChorusField (g, b);
            else if (kind == Kind::flanger)
                drawFlangerField (g, b);
            else   // flangus
                drawFlangusField (g, b);
        }

    private:
        void drawChorusField (juce::Graphics& g, juce::Rectangle<float> b) const
        {
            const auto depth = juce::jlimit (0.0f, 1.0f, get (pid::chDepth) * 0.01f);
            const auto delay = juce::jlimit (0.0f, 1.0f, (get (pid::chDelay) - 5.0f) / 25.0f);
            const auto feedback = juce::jlimit (-0.95f, 0.95f, get (pid::chFeedback) * 0.01f);
            const auto mix = juce::jlimit (0.0f, 1.0f, get (pid::chMix) * 0.01f);
            const auto motion = sweep * juce::MathConstants<float>::twoPi;
            const auto cy = b.getCentreY();
            const auto primary = themedTitleColour (colour);
            const auto secondary = feedback < 0.0f
                                     ? themedTitleColour (colours::cuePurple).interpolatedWith (primary, 0.30f)
                                     : themedTitleColour (colours::cueBlue).interpolatedWith (primary, 0.22f);

            g.setColour (colours::slot.withAlpha (isLight() ? 0.09f : 0.21f));
            g.fillRoundedRectangle (b, 3.0f);

            // Two soft pools drift in opposite directions, suggesting the
            // independent delay voices that produce the stereo chorus image.
            const auto glowXA = b.getX() + b.getWidth() * (0.50f + 0.37f * std::sin (motion));
            const auto glowXB = b.getX() + b.getWidth() * (0.50f - 0.37f * std::sin (motion * 0.83f + 1.1f));
            for (int voice = 0; voice < 2; ++voice)
            {
                const auto x = voice == 0 ? glowXA : glowXB;
                const auto c = voice == 0 ? primary : secondary;
                juce::ColourGradient glow (c.withAlpha (0.07f + 0.13f * mix), x, cy,
                                            c.withAlpha (0.0f),
                                            x + b.getWidth() * 0.30f, cy, true);
                g.setGradientFill (glow);
                g.fillRoundedRectangle (b, 3.0f);
            }

            // Fine delay taps span the whole faceplate but remain faint enough
            // for the controls and labels to stay immediately readable.
            for (int tap = 1; tap < 16; ++tap)
            {
                const auto xn = (float) tap / 16.0f;
                const auto x = b.getX() + xn * b.getWidth();
                const auto pulse = 0.5f + 0.5f * std::sin (motion + (float) tap * 0.72f);
                g.setColour ((tap % 2 == 0 ? primary : secondary)
                                .withAlpha ((0.035f + 0.045f * depth) * pulse));
                g.drawLine (x, b.getY() + 3.0f, x, b.getBottom() - 3.0f, 0.8f);
            }

            const int points = juce::jlimit (64, 112, (int) b.getWidth() / 2);
            const auto cycles = 2.0f + delay * 2.3f;
            const auto separation = b.getHeight() * (0.035f + 0.18f * depth);
            const auto amplitude = b.getHeight() * (0.055f + 0.105f * depth);
            const auto delayPhase = 0.36f + delay * 1.55f;

            const auto voiceY = [=] (float xn, int voice, float age)
            {
                const auto direction = voice == 0 ? -1.0f : 1.0f;
                const auto theta = juce::MathConstants<float>::twoPi
                                 * (cycles * xn - sweep + age * 0.055f)
                                 + (voice == 0 ? 0.0f : delayPhase);
                const auto breathe = 0.62f + 0.38f * std::sin (theta * 0.47f
                                                               + motion * direction);
                const auto regenerative = feedback * b.getHeight() * 0.035f
                                        * std::sin (theta * 2.0f - motion * 0.35f);
                return cy + direction * separation * breathe
                          + amplitude * std::sin (theta) + regenerative;
            };

            // A translucent ribbon between the two voices makes DEPTH and
            // DELAY legible as width and phase, not just decorative motion.
            juce::Path ribbon;
            for (int i = 0; i <= points; ++i)
            {
                const auto xn = (float) i / (float) points;
                const auto x = b.getX() + xn * b.getWidth();
                const auto y = voiceY (xn, 0, 0.0f);
                i == 0 ? ribbon.startNewSubPath (x, y) : ribbon.lineTo (x, y);
            }
            for (int i = points; i >= 0; --i)
            {
                const auto xn = (float) i / (float) points;
                ribbon.lineTo (b.getX() + xn * b.getWidth(), voiceY (xn, 1, 0.0f));
            }
            ribbon.closeSubPath();

            juce::ColourGradient ribbonFill (primary.withAlpha (0.025f + 0.11f * mix),
                                              b.getX(), b.getY(),
                                              secondary.withAlpha (0.025f + 0.10f * mix),
                                              b.getRight(), b.getBottom(), false);
            g.setGradientFill (ribbonFill);
            g.fillPath (ribbon);

            constexpr int trailCount = 3;
            for (int trail = trailCount - 1; trail >= 0; --trail)
            {
                const auto age = (float) trail / (float) (trailCount - 1);
                for (int voice = 0; voice < 2; ++voice)
                {
                    juce::Path wave;
                    for (int i = 0; i <= points; ++i)
                    {
                        const auto xn = (float) i / (float) points;
                        const auto x = b.getX() + xn * b.getWidth();
                        const auto y = voiceY (xn, voice, age);
                        i == 0 ? wave.startNewSubPath (x, y) : wave.lineTo (x, y);
                    }

                    const auto c = voice == 0 ? primary : secondary;
                    const auto alpha = (0.12f + 0.58f * mix) * (1.0f - age * 0.78f);
                    g.setColour (c.withAlpha (alpha));
                    g.strokePath (wave,
                                  juce::PathStrokeType (trail == 0 ? 2.0f : 1.0f,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
                }
            }

            // Paired moving nodes reinforce the two-voice identity at a glance.
            for (int voice = 0; voice < 2; ++voice)
            {
                const auto xn = 0.5f + 0.42f * std::sin (motion * (voice == 0 ? 1.0f : -0.79f)
                                                              + (float) voice * 1.4f);
                const auto x = b.getX() + xn * b.getWidth();
                const auto y = voiceY (xn, voice, 0.0f);
                const auto r = 2.4f + 1.8f * mix;
                const auto c = voice == 0 ? primary : secondary;
                g.setColour (c.withAlpha (0.48f + 0.38f * mix));
                g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
                g.setColour (colours::cueWhite.withAlpha (0.42f));
                g.drawEllipse (x - r - 2.5f, y - r - 2.5f,
                               r * 2.0f + 5.0f, r * 2.0f + 5.0f, 0.8f);
            }

            g.setColour (primary.interpolatedWith (secondary, 0.5f).withAlpha (0.20f));
            g.drawRoundedRectangle (b, 3.0f, 0.8f);
        }

        void drawFlangerField (juce::Graphics& g, juce::Rectangle<float> b) const
        {
            const auto feedback = juce::jlimit (-0.95f, 0.95f, get (pid::flFeedback) * 0.01f);
            const auto fbAmount = std::abs (feedback);
            const auto depth    = juce::jlimit (0.0f, 1.0f, get (pid::flDepth) * 0.01f);
            const auto mix      = juce::jlimit (0.0f, 1.0f, get (pid::flMix) * 0.01f);
            const auto motion   = sweep * juce::MathConstants<float>::twoPi;
            const auto lfo      = std::sin (motion);
            const auto shimmer  = 0.5f + 0.5f * std::sin (phase * 1.7f);
            const auto cy       = b.getCentreY();
            const auto scanX    = b.getX() + b.getWidth() * (0.5f + 0.43f * lfo);
            const auto fieldColour = feedback < 0.0f
                                       ? colour.interpolatedWith (colours::cuePurple, 0.34f)
                                       : colour;

            // A restrained glass well gives the moving response enough contrast
            // without competing with the knobs and their labels above it.
            g.setColour (colours::slot.withAlpha (isLight() ? 0.10f : 0.23f));
            g.fillRoundedRectangle (b, 3.0f);

            juce::ColourGradient movingGlow (fieldColour.withAlpha (0.09f + 0.15f * mix),
                                              scanX, cy,
                                              fieldColour.withAlpha (0.0f),
                                              scanX + b.getWidth() * 0.34f, cy, true);
            g.setGradientFill (movingGlow);
            g.fillRoundedRectangle (b, 3.0f);

            // Oscilloscope graticule. It spans the visual field so the panel
            // reads as one animated instrument rather than a separate display.
            g.setColour (colours::creamDim.withAlpha (isLight() ? 0.10f : 0.075f));
            for (int lane = 1; lane < 6; ++lane)
            {
                const auto y = b.getY() + b.getHeight() * (float) lane / 6.0f;
                g.drawLine (b.getX(), y, b.getRight(), y, 0.8f);
            }
            for (int column = 1; column < 12; ++column)
            {
                const auto x = b.getX() + b.getWidth() * (float) column / 12.0f;
                g.drawLine (x, b.getY(), x, b.getBottom(), 0.65f);
            }

            // Feedback increases the number and definition of the moving comb
            // notches. Their sweep follows the same RATE/DEPTH LFO as the DSP.
            const auto teeth = 7 + (int) std::lround (depth * 7.0f + fbAmount * 4.0f);
            const auto notchOffset = 0.5f + 0.5f * lfo * depth;
            for (int tooth = 0; tooth < teeth; ++tooth)
            {
                auto xNorm = ((float) tooth + notchOffset) / (float) teeth;
                if (feedback < 0.0f)
                    xNorm = 1.0f - xNorm;

                const auto x = b.getX() + xNorm * b.getWidth();
                const auto pulse = 0.55f + 0.45f * std::sin (motion * 0.7f + (float) tooth * 1.83f);
                g.setColour (fieldColour.withAlpha ((0.035f + 0.085f * fbAmount) * pulse));
                g.drawLine (x, b.getY(), x, b.getBottom(), 1.0f + 0.7f * fbAmount);
            }

            // Draw recent positions as fading response trails. This is a
            // normalised comb-filter magnitude curve, so changing polarity,
            // feedback, mix, or depth visibly changes the field's geometry.
            constexpr int trailCount = 3;
            const int points = juce::jlimit (64, 112, (int) b.getWidth() / 2);
            const auto combGain = juce::jlimit (0.12f, 0.91f,
                                                0.18f + 0.43f * mix + 0.30f * fbAmount);
            const auto minMagnitude = (1.0f - combGain) / (1.0f + combGain);
            const auto cycles = 5.0f + depth * 8.0f + fbAmount * 3.0f;
            const auto amplitude = b.getHeight() * (0.28f + 0.13f * depth);

            for (int trail = trailCount - 1; trail >= 0; --trail)
            {
                juce::Path response;
                const auto age = (float) trail / (float) (trailCount - 1);
                const auto trailPhase = motion - age * (0.22f + 0.42f * depth);

                for (int i = 0; i <= points; ++i)
                {
                    const auto xn = (float) i / (float) points;
                    auto theta = juce::MathConstants<float>::twoPi
                               * (cycles * xn + 0.32f * std::sin (trailPhase));
                    if (feedback < 0.0f)
                        theta += juce::MathConstants<float>::pi;

                    const auto magnitude = std::sqrt (juce::jmax (0.0f,
                        1.0f + combGain * combGain + 2.0f * combGain * std::cos (theta)))
                        / (1.0f + combGain);
                    const auto normalised = juce::jlimit (0.0f, 1.0f,
                        (magnitude - minMagnitude) / juce::jmax (0.001f, 1.0f - minMagnitude));
                    const auto x = b.getX() + xn * b.getWidth();
                    const auto y = cy + (0.5f - normalised) * amplitude * 2.0f
                                     + age * b.getHeight() * 0.055f;
                    i == 0 ? response.startNewSubPath (x, y) : response.lineTo (x, y);
                }

                const auto alpha = (0.09f + 0.55f * mix) * (1.0f - age * 0.77f);
                g.setColour (fieldColour.withAlpha (alpha));
                g.strokePath (response,
                              juce::PathStrokeType (trail == 0 ? 2.2f : 1.1f,
                                                    juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
            }

            // Bright sweep head and a small phase marker make slow rates feel
            // alive while remaining subtle enough to sit behind the controls.
            g.setColour (fieldColour.withAlpha (0.18f + 0.30f * mix));
            g.drawLine (scanX, b.getY() + 2.0f, scanX, b.getBottom() - 2.0f, 1.25f);
            const auto markerY = cy - lfo * amplitude * 0.72f;
            const auto markerR = 2.0f + 2.2f * shimmer + 1.5f * fbAmount;
            g.setColour (colours::cueWhite.withAlpha (0.34f + 0.46f * mix));
            g.fillEllipse (scanX - markerR, markerY - markerR, markerR * 2.0f, markerR * 2.0f);
            g.setColour (fieldColour.withAlpha (0.58f + 0.30f * mix));
            g.drawEllipse (scanX - markerR - 3.0f, markerY - markerR - 3.0f,
                           markerR * 2.0f + 6.0f, markerR * 2.0f + 6.0f, 1.0f);

            g.setColour (fieldColour.withAlpha (0.20f));
            g.drawRoundedRectangle (b, 3.0f, 0.8f);
        }

        void drawFlangusField (juce::Graphics& g, juce::Rectangle<float> b) const
        {
            const auto depth  = juce::jlimit (0.0f, 1.0f, get (pid::fgDepth) * 0.01f);
            const auto spread = juce::jlimit (0.0f, 1.0f, get (pid::fgSpread) * 0.01f);
            const auto mix    = juce::jlimit (0.0f, 1.0f, get (pid::fgMix) * 0.01f);
            const auto motion = sweep * juce::MathConstants<float>::twoPi;
            const auto cy = b.getCentreY();
            const auto primary = themedTitleColour (colour);
            const juce::Colour voiceColours[]
            {
                themedTitleColour (colours::cueBlue).interpolatedWith (primary, 0.28f),
                primary,
                themedTitleColour (colours::cuePurple).interpolatedWith (primary, 0.24f)
            };

            g.setColour (colours::slot.withAlpha (isLight() ? 0.09f : 0.22f));
            g.fillRoundedRectangle (b, 3.0f);

            // Three travelling colour blooms make the ensemble feel spatial
            // even before the individual phase voices are inspected closely.
            for (int voice = 0; voice < 3; ++voice)
            {
                const auto ph = motion + (float) voice * juce::MathConstants<float>::twoPi / 3.0f;
                const auto x = b.getX() + b.getWidth() * (0.50f + 0.36f * std::sin (ph));
                const auto y = cy + ((float) voice - 1.0f) * spread * b.getHeight() * 0.16f;
                juce::ColourGradient glow (voiceColours[voice].withAlpha (0.055f + 0.11f * mix),
                                            x, y, voiceColours[voice].withAlpha (0.0f),
                                            x + b.getWidth() * 0.24f, y, true);
                g.setGradientFill (glow);
                g.fillRoundedRectangle (b, 3.0f);
            }

            const auto hub = juce::Point<float> (b.getX() + b.getWidth() * 0.045f, cy);
            const auto fanHeight = b.getHeight() * (0.055f + 0.235f * spread);

            // Static fan rails establish the three-voice topology: the voices
            // start together, then open across the stereo field with SPREAD.
            for (int voice = 0; voice < 3; ++voice)
            {
                const auto targetY = cy + ((float) voice - 1.0f) * fanHeight;
                g.setColour (voiceColours[voice].withAlpha (0.055f + 0.045f * spread));
                g.drawLine (hub.x, hub.y, b.getRight(), targetY, 0.8f);
            }

            const int points = juce::jlimit (64, 112, (int) b.getWidth() / 2);
            const auto cycles = 2.7f + depth * 2.6f;
            const auto amplitude = b.getHeight() * (0.035f + 0.11f * depth);

            const auto voiceY = [=] (float xn, int voice, float age)
            {
                const auto voiceOffset = (float) voice - 1.0f;
                const auto opening = std::pow (xn, 0.72f) * fanHeight * voiceOffset;
                const auto phaseOffset = (float) voice * juce::MathConstants<float>::twoPi
                                        / 3.0f * (0.32f + 0.68f * spread);
                const auto theta = juce::MathConstants<float>::twoPi
                                 * (cycles * xn - sweep + age * 0.07f)
                                 + phaseOffset;
                const auto fineMotion = amplitude * 0.28f
                                      * std::sin (theta * 2.0f - motion * 0.43f
                                                  + voiceOffset * 0.8f);
                return cy + opening + amplitude * std::sin (theta) + fineMotion;
            };

            constexpr int trailCount = 3;
            for (int trail = trailCount - 1; trail >= 0; --trail)
            {
                const auto age = (float) trail / (float) (trailCount - 1);
                for (int voice = 0; voice < 3; ++voice)
                {
                    juce::Path wave;
                    for (int i = 0; i <= points; ++i)
                    {
                        const auto xn = (float) i / (float) points;
                        const auto x = b.getX() + xn * b.getWidth();
                        const auto y = voiceY (xn, voice, age);
                        i == 0 ? wave.startNewSubPath (x, y) : wave.lineTo (x, y);
                    }

                    const auto alpha = (0.09f + 0.54f * mix) * (1.0f - age * 0.80f);
                    g.setColour (voiceColours[voice].withAlpha (alpha));
                    g.strokePath (wave,
                                  juce::PathStrokeType (trail == 0 ? 1.85f : 0.95f,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
                }
            }

            // Phase particles move along each voice at offset positions. Their
            // changing separation clearly distinguishes FLANGUS from the
            // chorus braid and the flanger's comb-response scan.
            for (int voice = 0; voice < 3; ++voice)
            {
                for (int node = 0; node < 4; ++node)
                {
                    auto xn = std::fmod ((float) node * 0.25f + 0.12f * sweep
                                         + (float) voice * 0.11f, 1.0f);
                    if (xn < 0.0f)
                        xn += 1.0f;
                    const auto x = b.getX() + xn * b.getWidth();
                    const auto y = voiceY (xn, voice, 0.0f);
                    const auto pulse = 0.5f + 0.5f * std::sin (motion * 1.3f
                                                               + (float) node * 1.6f
                                                               + (float) voice);
                    const auto r = 1.4f + pulse * (1.2f + 1.0f * mix);
                    g.setColour (voiceColours[voice].withAlpha (0.26f + 0.48f * mix));
                    g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
                }
            }

            const auto hubPulse = 4.0f + 2.4f * (0.5f + 0.5f * std::sin (motion * 1.5f));
            for (int ring = 2; ring >= 0; --ring)
            {
                const auto r = hubPulse + (float) ring * 4.0f;
                g.setColour (voiceColours[ring].withAlpha (0.18f + 0.10f * mix));
                g.drawEllipse (hub.x - r, hub.y - r, r * 2.0f, r * 2.0f, 0.9f);
            }
            g.setColour (colours::cueWhite.withAlpha (0.40f + 0.30f * mix));
            g.fillEllipse (hub.x - 1.8f, hub.y - 1.8f, 3.6f, 3.6f);

            g.setColour (primary.withAlpha (0.20f));
            g.drawRoundedRectangle (b, 3.0f, 0.8f);
        }

        void timerCallback() override
        {
            if (! shouldAnimate())
            {
                lastFrameMs = 0.0;
                return;
            }

            const auto powerID = kind == Kind::chorus ? pid::chOn
                               : kind == Kind::flanger ? pid::flOn
                                                       : pid::fgOn;
            if (get (powerID) <= 0.5f)
            {
                lastFrameMs = 0.0;
                return;
            }

            const auto nowMs = juce::Time::getMillisecondCounterHiRes();
            const auto dt = lastFrameMs > 0.0
                ? (float) juce::jlimit (0.0, 0.10, (nowMs - lastFrameMs) * 0.001)
                : 1.0f / 24.0f;
            lastFrameMs = nowMs;

            const auto rate = get (kind == Kind::chorus ? pid::chRate
                                 : kind == Kind::flanger ? pid::flRate
                                                         : pid::fgRate);
            phase += dt * (3.0f + rate * 3.0f);
            sweep += rate * dt;
            if (phase > 1000.0f) phase -= 1000.0f;
            if (sweep > 1000.0f) sweep -= 1000.0f;
            repaint();
        }

        bool shouldAnimate() const
        {
            if (! isShowing())
                return false;

            if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
            {
                const auto visibleBounds = viewport->getLocalBounds();
                const auto boundsInViewport = viewport->getLocalArea (this, getLocalBounds());
                return visibleBounds.intersects (boundsInViewport);
            }

            return true;
        }

        float get (const char* paramID) const
        {
            if (auto* raw = apvts.getRawParameterValue (paramID))
                return raw->load();
            return 0.0f;
        }

        juce::AudioProcessorValueTreeState& apvts;
        Kind kind;
        juce::Colour colour;
        float phase = 0.0f, sweep = 0.0f;
        double lastFrameMs = 0.0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModViz)
    };

    //==========================================================================
    class ChorusPanel final : public ModulePanel
    {
    public:
        explicit ChorusPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "CHORUS", pid::chOn, colours::cueGreen)
        {
            addAndMakeVisible (viz);
            viz.toBack();

            del.setTooltip ("Base delay time for the chorus voices");
            fb.setTooltip ("Regeneration around the chorus delay line");
            updateDetailControls();
            enableDetailsMode();
        }

    private:
        juce::Slider& rate  { addKnob (pid::chRate, "RATE", " HZ", 2) };
        juce::Slider& depth { addKnob (pid::chDepth, "DEPTH", " %", 0) };
        juce::Slider& del   { addKnob (pid::chDelay, "DELAY", " MS", 1) };
        juce::Slider& fb    { addKnob (pid::chFeedback, "FEEDBACK", " %", 0) };
        juce::Slider& mix   { addKnob (pid::chMix, "MIX", " %", 0) };

        ModViz viz { apvts, ModViz::Kind::chorus, colours::cueGreen };

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 120 || area.getHeight() < 48)
                return;

            const auto amount = getDetailsAmount();
            const auto compactHero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.47f));
            const auto expandedHero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.28f));
            const auto hero = modulation_card_layout::interpolate (compactHero, expandedHero, amount);
            viz.setBounds (hero.reduced (2));

            const auto compactGrid = area.withTrimmedLeft (compactHero.getWidth() + 8);
            const auto expandedGrid = area.withTrimmedLeft (expandedHero.getWidth() + 8);
            std::array<juce::Rectangle<int>, 4> compactCells;
            std::array<juce::Rectangle<int>, 8> expandedCells;
            for (int i = 0; i < 4; ++i)
                compactCells[(size_t) i] = modulation_card_layout::gridCell (
                    compactGrid, i % 2, i / 2, 2, 2);
            for (int i = 0; i < 8; ++i)
                expandedCells[(size_t) i] = modulation_card_layout::gridCell (
                    expandedGrid, i % 4, i / 4, 4, 2);

            const auto compactMix = compactCells[2].getUnion (compactCells[3]);
            const auto expandedMix = expandedCells[4].getUnion (expandedCells[7]);
            const auto knobSize = juce::roundToInt (48.0f - amount * 9.0f);
            placeKnob (rate, modulation_card_layout::interpolate (
                                compactCells[0], expandedCells[0], amount), knobSize);
            placeKnob (depth, modulation_card_layout::interpolate (
                                 compactCells[1], expandedCells[1], amount), knobSize);
            placeKnob (mix, modulation_card_layout::interpolate (
                               compactMix, expandedMix, amount), knobSize);
            placeKnob (del, expandedCells[2], 39);
            placeKnob (fb, expandedCells[3], 39);
        }

        void cardDetailsChanged() override
        {
            updateDetailControls();
        }

        void updateDetailControls()
        {
            const auto amount = getDetailsAmount();
            const auto visible = shouldShowDetailControls();
            for (auto* control : { &del, &fb })
            {
                setControlVisible (*control, visible);
                setControlAlpha (*control, amount);
                control->setInterceptsMouseClicks (amount > 0.94f, false);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChorusPanel)
    };

    //==========================================================================
    class FlangerPanel final : public ModulePanel
    {
    public:
        explicit FlangerPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "FLANGER", pid::flOn, colours::cueBlue)
        {
            addAndMakeVisible (viz);
            viz.toBack();
        }

    private:
        juce::Slider& rate  { addKnob (pid::flRate, "RATE", " HZ", 2) };
        juce::Slider& depth { addKnob (pid::flDepth, "DEPTH", " %", 0) };
        juce::Slider& fb    { addKnob (pid::flFeedback, "FEEDBACK", " %", 0) };
        juce::Slider& mix   { addKnob (pid::flMix, "MIX", " %", 0) };

        ModViz viz { apvts, ModViz::Kind::flanger, colours::cueBlue };

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 120 || area.getHeight() < 48)
                return;

            const auto hero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.44f));
            viz.setBounds (hero.reduced (2));
            const auto grid = area.withTrimmedLeft (hero.getWidth() + 8);
            const auto cell = [&] (int index)
            {
                return modulation_card_layout::gridCell (grid, index % 2, index / 2, 2, 2);
            };
            placeKnob (rate,  cell (0), 46);
            placeKnob (depth, cell (1), 46);
            placeKnob (fb,    cell (2), 46);
            placeKnob (mix,   cell (3), 46);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlangerPanel)
    };

    //==========================================================================
    class FlangusPanel final : public ModulePanel
    {
    public:
        explicit FlangusPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "FLANGUS", pid::fgOn, colours::cuePurple)
        {
            addAndMakeVisible (viz);
            viz.toBack();
        }

    private:
        juce::Slider& rate   { addKnob (pid::fgRate, "RATE", " HZ", 2) };
        juce::Slider& depth  { addKnob (pid::fgDepth, "DEPTH", " %", 0) };
        juce::Slider& spread { addKnob (pid::fgSpread, "SPREAD", " %", 0) };
        juce::Slider& mix    { addKnob (pid::fgMix, "MIX", " %", 0) };

        ModViz viz { apvts, ModViz::Kind::flangus, colours::cuePurple };

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 120 || area.getHeight() < 48)
                return;

            const auto hero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.44f));
            viz.setBounds (hero.reduced (2));
            const auto grid = area.withTrimmedLeft (hero.getWidth() + 8);
            const auto cell = [&] (int index)
            {
                return modulation_card_layout::gridCell (grid, index % 2, index / 2, 2, 2);
            };
            placeKnob (rate,   cell (0), 46);
            placeKnob (depth,  cell (1), 46);
            placeKnob (spread, cell (2), 46);
            placeKnob (mix,    cell (3), 46);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlangusPanel)
    };
}
