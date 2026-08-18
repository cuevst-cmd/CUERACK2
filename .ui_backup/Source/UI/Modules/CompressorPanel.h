#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"

#include <array>
#include <cmath>

namespace cue
{
    // Compressor-only benchmark control. It keeps JUCE's Slider and existing
    // SliderAttachment intact; this class changes only message-thread paint.
    class CompressorKnobLookAndFeel final : public CueLookAndFeel
    {
    public:
        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                               float position, float startAngle, float endAngle,
                               juce::Slider& slider) override
        {
            if (width <= 2 || height <= 2)
                return;

            const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
            const auto centre = bounds.getCentre();
            const auto radius = juce::jmax (2.0f,
                juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f);
            const auto angle = startAngle + position * (endAngle - startAngle);
            const auto alpha = slider.isEnabled() ? 1.0f : 0.36f;
            const auto accent = slider.findColour (juce::Slider::thumbColourId);
            const auto focused = slider.isMouseOverOrDragging();

            const auto trackRadius = radius - 2.0f;
            juce::Path track;
            track.addCentredArc (centre.x, centre.y, trackRadius, trackRadius, 0.0f,
                                 startAngle, endAngle, true);
            g.setColour (juce::Colour (0xff05080d).withAlpha (0.92f * alpha));
            g.strokePath (track, juce::PathStrokeType (2.4f,
                                                       juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));

            if (position > 0.001f)
            {
                juce::Path valueArc;
                valueArc.addCentredArc (centre.x, centre.y, trackRadius, trackRadius, 0.0f,
                                        startAngle, angle, true);
                g.setColour (accent.withAlpha ((focused ? 1.0f : 0.82f) * alpha));
                g.strokePath (valueArc, juce::PathStrokeType (2.4f,
                                                              juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
            }

            if (focused)
            {
                g.setColour (accent.withAlpha (0.13f * alpha));
                g.fillEllipse (centre.x - radius, centre.y - radius,
                               radius * 2.0f, radius * 2.0f);
            }

            const auto skirtRadius = radius - 5.5f;
            g.setColour (juce::Colours::black.withAlpha (0.58f * alpha));
            g.fillEllipse (centre.x - skirtRadius, centre.y - skirtRadius + 2.0f,
                           skirtRadius * 2.0f, skirtRadius * 2.0f);

            const auto capRadius = skirtRadius - 1.0f;
            juce::ColourGradient cap (juce::Colour (0xff697586).withAlpha (alpha),
                                      centre.x - capRadius * 0.42f,
                                      centre.y - capRadius * 0.48f,
                                      juce::Colour (0xff111721).withAlpha (alpha),
                                      centre.x + capRadius * 0.68f,
                                      centre.y + capRadius * 0.72f,
                                      false);
            g.setGradientFill (cap);
            g.fillEllipse (centre.x - capRadius, centre.y - capRadius,
                           capRadius * 2.0f, capRadius * 2.0f);

            g.setColour (juce::Colours::white.withAlpha (0.18f * alpha));
            g.drawEllipse (centre.x - capRadius + 0.5f, centre.y - capRadius + 0.5f,
                           capRadius * 2.0f - 1.0f, capRadius * 2.0f - 1.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.22f * alpha));
            g.fillEllipse (centre.x - capRadius * 0.42f,
                           centre.y - capRadius * 0.48f,
                           capRadius * 0.22f, capRadius * 0.15f);

            const auto pointerStart = centre.getPointOnCircumference (capRadius * 0.18f, angle);
            const auto pointerEnd = centre.getPointOnCircumference (capRadius * 0.78f, angle);
            g.setColour (juce::Colours::white.withAlpha (0.94f * alpha));
            g.drawLine ({ pointerStart, pointerEnd }, juce::jmax (1.6f, capRadius * 0.11f));
            g.setColour (accent.withAlpha (0.96f * alpha));
            g.fillEllipse (centre.x - 1.5f, centre.y - 1.5f, 3.0f, 3.0f);
        }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                               bool highlighted, bool down) override
        {
            auto row = button.getLocalBounds().toFloat();
            auto track = row.removeFromLeft (28.0f).withSizeKeepingCentre (26.0f, 14.0f);
            const auto on = button.getToggleState();
            const auto accent = button.findColour (juce::ToggleButton::tickColourId);

            g.setColour (on ? accent.withAlpha (down ? 0.72f : 0.92f)
                            : juce::Colour (0xff202a37));
            g.fillRoundedRectangle (track, 7.0f);
            g.setColour ((on ? accent : juce::Colour (0xff718096))
                             .withAlpha (highlighted ? 0.95f : 0.58f));
            g.drawRoundedRectangle (track, 7.0f, 1.0f);

            const auto dotSize = 8.0f;
            const auto dotX = on ? track.getRight() - dotSize - 3.0f : track.getX() + 3.0f;
            g.setColour (juce::Colours::white.withAlpha (0.94f));
            g.fillEllipse (dotX, track.getCentreY() - dotSize * 0.5f, dotSize, dotSize);

            g.setColour (juce::Colour (0xffaab5c4).withAlpha (button.isEnabled() ? 0.92f : 0.38f));
            g.setFont (monoFont (8.0f, true));
            g.drawText (button.getButtonText().toUpperCase(), row.toNearestInt().withTrimmedLeft (5),
                        juce::Justification::centredLeft, false);
        }
    };

    // Apple-inspired dark titanium benchmark card. Compact mode exposes the
    // four compressor-shaping controls; MORE reveals every existing parameter
    // without recreating controls or APVTS attachments.
    class CompressorPanel final : public ModulePanel,
                                  private juce::Timer
    {
    public:
        explicit CompressorPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "COMPRESSOR", pid::compOn, colours::cueTubeBlue)
        {
            setRackHardwareVisible (false);
            setDarkCardChrome (true);

            for (auto* slider : allSliders())
            {
                slider->setLookAndFeel (&knobLook);
                slider->setMouseDragSensitivity (170);
            }

            makeup.setTooltip ("Output gain after compression");
            ratio.setTooltip ("Amount of compression above the threshold");
            thresh.setTooltip ("Level where gain reduction begins");
            attack.setTooltip ("How quickly compression catches transients");
            release.setTooltip ("How quickly gain reduction recovers");
            knee.setTooltip ("Gain-reduction knee: hard, medium or soft");
            thrust.setTooltip ("Sidechain tilt: progressively reduces low-frequency pumping");
            optoMode.setTooltip ("Optical T4 model: peak-sensitive, program-dependent recovery");
            optoMode.getProperties().set ("cueToggleFontSize", 8.0);
            optoMode.setName ("Opto T4 compressor model");
            optoMode.setLookAndFeel (&knobLook);
            mix.setTooltip ("Parallel blend between dry and tube/opto paths");

            enableDetailsMode();

            updateSecondaryControls();
            applyCardColours();
        }

        ~CompressorPanel() override
        {
            stopTimer();
            for (auto* slider : allSliders())
            {
                slider->setLookAndFeel (nullptr);
            }
            optoMode.setLookAndFeel (nullptr);
        }

        void setGRSource (std::function<float()> sourceDb)
        {
            grSource = std::move (sourceDb);
            lastFrameMs = juce::Time::getMillisecondCounterHiRes();
            startTimerHz (30);
        }

        void refreshColours() override
        {
            ModulePanel::refreshColours();
            knobLook.refreshColours();
            applyCardColours();
            repaint();
        }

    private:
        CompressorKnobLookAndFeel knobLook;

        juce::Slider& makeup  { addKnob (pid::compMakeup,  "GAIN", " DB") };
        juce::Slider& ratio   { addChoiceKnob (pid::compRatio,  "RATIO", compRatios) };
        juce::Slider& thresh  { addKnob (pid::compThresh, "THRESHOLD", " DB") };
        juce::Slider& attack  { addChoiceKnob (pid::compAttack, "ATTACK", compAttacks, " MS") };
        juce::Slider& release { addKnob (pid::compRelease, "RELEASE", " S", 2) };
        juce::Slider& knee    { addChoiceKnob (pid::compKnee, "KNEE", compKnees) };
        juce::Slider& thrust  { addChoiceKnob (pid::compThrust, "SC TILT", compThrusts) };
        juce::ToggleButton& optoMode { addToggle (pid::compType, "OPTO T4") };
        juce::Slider& mix     { addKnob (pid::compMix, "MIX", " %", 0) };

        juce::Rectangle<int> heroRect, meterRect, lampRect;
        std::function<float()> grSource;
        std::array<float, 24> grHistory {};
        size_t historyWrite = 0;
        int historyMotionFrames = 0;

        float displayedGr = 0.0f;
        float needleVelocity = 0.0f;
        float hoverAmount = 0.0f;
        double lastFrameMs = 0.0;

        std::array<juce::Slider*, 8> allSliders()
        {
            return { &makeup, &ratio, &thresh, &attack, &release, &knee, &thrust, &mix };
        }

        std::array<juce::Slider*, 4> secondarySliders()
        {
            return { &makeup, &knee, &thrust, &mix };
        }

        static float approach (float current, float target, float dt, float timeConstant)
        {
            const auto amount = 1.0f - std::exp (-dt / juce::jmax (0.001f, timeConstant));
            return current + (target - current) * amount;
        }

        void applyCardColours()
        {
            const auto labelInk = juce::Colour (0xffaab5c4);
            for (auto* slider : allSliders())
                setControlLabelColour (*slider, labelInk);
            optoMode.setColour (juce::ToggleButton::tickColourId, colours::cueTubeBlue);
        }

        void updateSecondaryControls()
        {
            const auto detail = getDetailsAmount();
            const auto visible = shouldShowDetailControls();
            for (auto* slider : secondarySliders())
            {
                setControlVisible (*slider, visible);
                setControlAlpha (*slider, detail);
                slider->setInterceptsMouseClicks (detail > 0.94f, false);
                slider->setWantsKeyboardFocus (detail > 0.94f);
            }

            optoMode.setVisible (visible);
            optoMode.setAlpha (detail);
            optoMode.setInterceptsMouseClicks (detail > 0.94f, false);
            optoMode.setWantsKeyboardFocus (detail > 0.94f);
        }

        void cardDetailsChanged() override { updateSecondaryControls(); }

        void timerCallback() override
        {
            const auto nowMs = juce::Time::getMillisecondCounterHiRes();
            if (! isShowing())
            {
                lastFrameMs = nowMs;
                return;
            }

            const auto dt = (float) juce::jlimit (1.0 / 120.0, 0.1,
                                                  (nowMs - lastFrameMs) * 0.001);
            lastFrameMs = nowMs;

            const auto previousDisplay = displayedGr;
            auto target = 0.0f;
            if (isPowered() && grSource != nullptr)
            {
                const auto reduction = -grSource();
                if (std::isfinite (reduction))
                    target = juce::jlimit (0.0f, 24.0f, reduction);
            }

            needleVelocity += (target - displayedGr) * 0.22f;
            needleVelocity *= 0.70f;
            displayedGr = juce::jlimit (-0.6f, 24.0f, displayedGr + needleVelocity);
            if (std::abs (target - displayedGr) < 0.008f
                && std::abs (needleVelocity) < 0.008f)
            {
                displayedGr = target;
                needleVelocity = 0.0f;
            }

            const auto historyValue = juce::jmax (0.0f, displayedGr);
            if (std::abs (grHistory[historyWrite] - historyValue) > 0.02f)
                historyMotionFrames = (int) grHistory.size();
            grHistory[historyWrite] = historyValue;
            historyWrite = (historyWrite + 1) % grHistory.size();

            const auto previousHover = hoverAmount;
            const auto hoverTarget = isShowing() && isMouseOver (true) ? 1.0f : 0.0f;
            hoverAmount = approach (hoverAmount, hoverTarget, dt, 0.10f);

            if (std::abs (hoverAmount - hoverTarget) < 0.002f)
                hoverAmount = hoverTarget;

            const auto surfaceChanged = ! juce::approximatelyEqual (previousHover, hoverAmount);
            const auto meterChanged = ! juce::approximatelyEqual (previousDisplay, displayedGr)
                                      || historyMotionFrames > 0;

            if (historyMotionFrames > 0)
                --historyMotionFrames;

            if (surfaceChanged)
                repaint();
            else if (meterChanged)
                repaint (meterRect.expanded (18));
        }

        static juce::Rectangle<int> interpolate (juce::Rectangle<int> from,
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

        static juce::Rectangle<int> gridCell (juce::Rectangle<int> grid, int column,
                                               int row, int columns, int rows)
        {
            const auto left = grid.getX() + grid.getWidth() * column / columns;
            const auto right = grid.getX() + grid.getWidth() * (column + 1) / columns;
            const auto top = grid.getY() + grid.getHeight() * row / rows;
            const auto bottom = grid.getY() + grid.getHeight() * (row + 1) / rows;
            return { left, top, right - left, bottom - top };
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 80 || area.getHeight() < 40)
                return;

            const auto detail = getDetailsAmount();
            const auto compactHero = area.withWidth (
                juce::roundToInt ((float) area.getWidth() * 0.53f));
            auto compactGrid = area.withTrimmedLeft (compactHero.getWidth() + 10);

            const auto expandedHero = area.withWidth (
                juce::roundToInt ((float) area.getWidth() * 0.275f));
            auto expandedGrid = area.withTrimmedLeft (expandedHero.getWidth() + 9);

            heroRect = interpolate (compactHero, expandedHero, detail);
            meterRect = heroRect.reduced (6, 5);
            meterRect.removeFromBottom (juce::roundToInt (detail * 24.0f));
            lampRect = { meterRect.getRight() - 16, meterRect.getY() + 10, 7, 7 };

            std::array<juce::Rectangle<int>, 4> compactCells;
            for (int i = 0; i < 4; ++i)
                compactCells[(size_t) i] = gridCell (compactGrid, i % 2, i / 2, 2, 2);

            std::array<juce::Rectangle<int>, 8> expandedCells;
            for (int i = 0; i < 8; ++i)
                expandedCells[(size_t) i] = gridCell (expandedGrid, i % 4, i / 4, 4, 2);

            const auto knobSize = juce::roundToInt (50.0f - detail * 11.0f);
            placeKnob (thresh, interpolate (compactCells[0], expandedCells[2], detail), knobSize);
            placeKnob (ratio, interpolate (compactCells[1], expandedCells[1], detail), knobSize);
            placeKnob (attack, interpolate (compactCells[2], expandedCells[3], detail), knobSize);
            placeKnob (release, interpolate (compactCells[3], expandedCells[4], detail), knobSize);

            placeKnob (makeup, expandedCells[0], 39);
            placeKnob (knee, expandedCells[5], 39);
            placeKnob (thrust, expandedCells[6], 39);
            placeKnob (mix, expandedCells[7], 39);

            auto modeArea = heroRect.reduced (8, 0).removeFromBottom (21);
            optoMode.setBounds (modeArea.withSizeKeepingCentre (
                juce::jmin (92, modeArea.getWidth()), 20));
            updateSecondaryControls();
        }

        float titleFontHeight() const override { return 16.0f; }

        void paintPanelSurface (juce::Graphics& g, juce::Rectangle<float> bounds) override
        {
            if (bounds.getWidth() < 20.0f || bounds.getHeight() < 20.0f)
                return;

            const auto card = bounds.reduced (5.5f, 4.5f).withTrimmedBottom (2.0f);
            const auto corner = 15.0f;

            g.setColour (juce::Colours::black.withAlpha (0.10f + hoverAmount * 0.03f));
            g.fillRoundedRectangle (card.expanded (2.0f).translated (0.0f, 4.0f), corner + 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.22f + hoverAmount * 0.04f));
            g.fillRoundedRectangle (card.expanded (1.0f).translated (0.0f, 2.5f), corner + 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.46f));
            g.fillRoundedRectangle (card.translated (0.0f, 1.0f), corner);

            juce::ColourGradient titanium (juce::Colour (0xff273140),
                                           card.getCentreX(), card.getY(),
                                           juce::Colour (0xff080c13),
                                           card.getCentreX(), card.getBottom(), false);
            titanium.addColour (0.34, juce::Colour (0xff18212d));
            titanium.addColour (0.72, juce::Colour (0xff0d131d));
            g.setGradientFill (titanium);
            g.fillRoundedRectangle (card, corner);

            const auto glowAlpha = 0.10f + hoverAmount * 0.10f;
            juce::ColourGradient accentWash (colours::cueTubeBlue.withAlpha (glowAlpha),
                                             card.getRight() - card.getWidth() * 0.24f,
                                             card.getY() + card.getHeight() * 0.18f,
                                             colours::cueTubeBlue.withAlpha (0.0f),
                                             card.getRight() - card.getWidth() * 0.62f,
                                             card.getY() + card.getHeight() * 0.80f,
                                             true);
            g.setGradientFill (accentWash);
            g.fillRoundedRectangle (card, corner);

            juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.105f + hoverAmount * 0.035f),
                                        card.getCentreX(), card.getY(),
                                        juce::Colours::white.withAlpha (0.0f),
                                        card.getCentreX(), card.getY() + card.getHeight() * 0.47f,
                                        false);
            g.setGradientFill (sheen);
            g.fillRoundedRectangle (card.reduced (1.0f), corner - 1.0f);

            g.setColour (juce::Colours::white.withAlpha (0.16f + hoverAmount * 0.06f));
            g.drawRoundedRectangle (card.reduced (0.5f), corner, 1.0f);
            g.setColour (colours::cueTubeBlue.withAlpha (0.50f + hoverAmount * 0.28f));
            g.drawLine (card.getX() + corner, card.getY() + 1.0f,
                        card.getRight() - corner, card.getY() + 1.0f, 1.2f);
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (meterRect.getWidth() < 70 || meterRect.getHeight() < 40)
                return;

            auto glass = meterRect.toFloat();
            g.setColour (juce::Colours::black.withAlpha (0.42f));
            g.fillRoundedRectangle (glass.translated (0.0f, 1.5f), 10.0f);

            juce::ColourGradient well (juce::Colour (0xff101824), glass.getCentreX(), glass.getY(),
                                       juce::Colour (0xff05080d), glass.getCentreX(), glass.getBottom(), false);
            g.setGradientFill (well);
            g.fillRoundedRectangle (glass, 10.0f);

            const auto activity = juce::jlimit (0.0f, 1.0f, juce::jmax (0.0f, displayedGr) / 12.0f);
            juce::ColourGradient glow (colours::cueTubeBlue.withAlpha (0.09f + activity * 0.17f),
                                       glass.getRight() - 18.0f, glass.getCentreY(),
                                       colours::cueTubeBlue.withAlpha (0.0f),
                                       glass.getX() + glass.getWidth() * 0.32f, glass.getCentreY(), true);
            g.setGradientFill (glow);
            g.fillRoundedRectangle (glass, 10.0f);

            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (glass.reduced (0.5f), 10.0f, 1.0f);
            g.setColour (colours::cueTubeBlue.withAlpha (0.24f + hoverAmount * 0.14f));
            g.drawLine (glass.getX() + 10.0f, glass.getY() + 1.0f,
                        glass.getRight() - 10.0f, glass.getY() + 1.0f, 1.0f);

            auto inner = meterRect.reduced (10, 7);
            auto heading = inner.removeFromTop (26);
            auto valueArea = heading.removeFromRight (juce::jmin (92, heading.getWidth() / 2));
            g.setFont (monoFont (7.6f, true));
            g.setColour (juce::Colour (0xffaab5c4).withAlpha (0.86f));
            g.drawText (isPowered() ? "GAIN REDUCTION" : "BYPASSED", heading,
                        juce::Justification::centredLeft, false);

            const auto value = juce::jmax (0.0f, displayedGr);
            g.setFont (monoFont (16.0f, true));
            g.setColour (value > 10.0f ? colours::cueRed : juce::Colours::white);
            g.drawText (juce::String (value, 1), valueArea.removeFromLeft (
                            juce::jmax (28, valueArea.getWidth() - 20)),
                        juce::Justification::centredRight, false);
            g.setFont (monoFont (7.0f, true));
            g.setColour (juce::Colour (0xffaab5c4));
            g.drawText ("DB", valueArea, juce::Justification::centredLeft, false);

            g.setColour (isPowered() ? colours::cueGreen : colours::creamDim);
            g.fillEllipse (lampRect.toFloat());
            if (isPowered())
            {
                g.setColour (colours::cueGreen.withAlpha (0.16f + activity * 0.18f));
                g.fillEllipse (lampRect.toFloat().expanded (4.0f + activity * 2.0f));
            }

            auto plot = inner.reduced (0, 3);
            if (plot.getWidth() <= 20 || plot.getHeight() <= 8)
                return;

            for (int line = 1; line <= 3; ++line)
            {
                const auto y = plot.getBottom() - plot.getHeight() * line / 4;
                g.setColour (juce::Colours::white.withAlpha (0.045f));
                g.drawHorizontalLine (y, (float) plot.getX(), (float) plot.getRight());
            }

            constexpr int count = 24;
            constexpr float gap = 2.0f;
            const auto barWidth = juce::jmax (1.0f,
                ((float) plot.getWidth() - gap * (float) (count - 1)) / (float) count);
            for (int i = 0; i < count; ++i)
            {
                const auto sample = grHistory[(historyWrite + (size_t) i) % grHistory.size()];
                const auto amount = juce::jlimit (0.0f, 1.0f, sample / 18.0f);
                const auto height = 2.5f + amount * ((float) plot.getHeight() - 2.5f);
                const auto x = (float) plot.getX() + (barWidth + gap) * (float) i;
                const auto y = (float) plot.getBottom() - height;
                auto colour = colours::cueTubeBlue.interpolatedWith (colours::cuePurple,
                                                                     (float) i / (float) count * 0.55f);
                if (sample > 12.0f)
                    colour = colour.interpolatedWith (colours::cueRed,
                                                       juce::jlimit (0.0f, 1.0f, (sample - 12.0f) / 8.0f));
                colour = colour.withAlpha (0.34f + 0.60f * ((float) i / (float) (count - 1)));
                g.setColour (colour);
                g.fillRoundedRectangle (x, y, barWidth, height, barWidth * 0.5f);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompressorPanel)
    };
}
