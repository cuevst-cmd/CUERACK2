#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <array>

namespace cue
{
    namespace halftime_card_layout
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
    // HalftimeViz — two lanes: IN scrolls at full speed, OUT shows the same
    // wave stretched to 2x (or 4x) wavelength scrolling at half (quarter)
    // speed. Window ticks sweep past showing the grain cycle; MIX sets
    // intensity.
    // ========================================================================
    class HalftimeViz final : public juce::Component,
                              private juce::Timer
    {
    public:
        explicit HalftimeViz (juce::AudioProcessorValueTreeState& s) : apvts (s)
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
            const auto b = getLocalBounds().toFloat().reduced (10.0f, 6.0f);
            if (b.getWidth() < 80.0f || b.getHeight() < 44.0f)
                return;

            juce::ColourGradient glass (juce::Colour (0xff111a26), b.getCentreX(), b.getY(),
                                        juce::Colour (0xff05080e), b.getCentreX(), b.getBottom(), false);
            g.setGradientFill (glass);
            g.fillRoundedRectangle (b, 9.0f);
            g.setColour (colours::cueCyan.withAlpha (0.20f));
            g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, 1.0f);

            const auto mix     = get (pid::htMix) * 0.01f;
            const auto quarter = get (pid::htSpeed) > 0.5f;
            const auto stretch = quarter ? 4.0f : 2.0f;
            const auto alpha   = 0.35f + 0.6f * mix;

            auto lanes = b;
            auto top    = lanes.removeFromTop (lanes.getHeight() * 0.5f).reduced (0.0f, 3.0f);
            auto bottom = lanes.reduced (0.0f, 3.0f);

            const auto cardDim = juce::Colour (0xff9aa7b8);
            g.setColour (cardDim.withAlpha (0.3f));
            g.drawLine (b.getX(), b.getCentreY(), b.getRight(), b.getCentreY(), 1.0f);

            g.setFont (monoFont (8.5f));
            g.setColour (cardDim);
            g.drawText ("IN",  (int) b.getX() - 2, (int) top.getY() - 2, 24, 10, juce::Justification::left, false);
            g.drawText ("OUT", (int) b.getX() - 2, (int) bottom.getY() - 2, 26, 10, juce::Justification::left, false);

            const auto k = juce::MathConstants<float>::twoPi * 5.0f / b.getWidth();

            drawWave (g, top,    k,           phase,           colours::cueCyan.withAlpha (alpha * 0.8f));
            drawWave (g, bottom, k / stretch, phase / stretch, colours::cueCyan.withAlpha (alpha));

            // grain-window tick sweeping the OUT lane
            const auto tickX = bottom.getX() + std::fmod (phase * 14.0f, bottom.getWidth());
            g.setColour (colours::cueCyan.withAlpha (0.5f * alpha));
            g.drawLine (tickX, bottom.getY(), tickX, bottom.getBottom(), 1.0f);
        }

    private:
        void drawWave (juce::Graphics& g, juce::Rectangle<float> lane, float k,
                       float ph, juce::Colour c) const
        {
            juce::Path p;
            const auto cy = lane.getCentreY();
            const auto amp = lane.getHeight() * 0.42f;
            constexpr int points = 64;
            for (int i = 0; i <= points; ++i)
            {
                const auto x = lane.getX() + lane.getWidth() * (float) i / (float) points;
                const auto y = cy + amp * std::sin (k * (x - lane.getX()) - ph * 9.0f);
                i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
            }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }

        void timerCallback() override
        {
            if (! shouldAnimate() || get (pid::htOn) <= 0.5f)
            {
                lastFrameMs = 0.0;
                return;
            }

            const auto nowMs = juce::Time::getMillisecondCounterHiRes();
            const auto dt = lastFrameMs > 0.0
                ? (float) juce::jlimit (0.0, 0.10, (nowMs - lastFrameMs) * 0.001)
                : 1.0f / 24.0f;
            lastFrameMs = nowMs;
            phase += dt;
            if (phase > 4000.0f)
                phase = 0.0f;
            repaint();
        }

        bool shouldAnimate() const
        {
            if (! isShowing())
                return false;

            if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
            {
                const auto boundsInViewport = viewport->getLocalArea (this, getLocalBounds());
                return viewport->getLocalBounds().intersects (boundsInViewport);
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
        float phase = 0.0f;
        double lastFrameMs = 0.0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HalftimeViz)
    };

    //==========================================================================
    class HalftimePanel final : public ModulePanel
    {
    public:
        explicit HalftimePanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "HALFTIME", pid::htOn, colours::cueCyan)
        {
            addAndMakeVisible (viz);
            viz.toBack();

            window.setTooltip ("Crossfade window length for the slowed stream");
            smooth.setTooltip ("Transition smoothing around grain boundaries");
            updateDetailControls();
            enableDetailsMode();
        }

    private:
        juce::Slider& speed  { addChoiceKnob (pid::htSpeed, "SPEED", halftimeSpeeds) };
        juce::Slider& window { addKnob (pid::htWindow, "WINDOW", " MS", 0) };
        juce::Slider& bars   { addChoiceKnob (pid::htBars, "BARS", halftimeBars) };
        juce::Slider& smooth { addKnob (pid::htSmooth, "SMOOTH", " MS", 1) };
        juce::Slider& mix    { addKnob (pid::htMix, "MIX", " %", 0) };
        juce::ToggleButton& sync { addToggle (pid::htSync, "SYNC") };

        HalftimeViz viz { apvts };

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 120 || area.getHeight() < 48)
                return;

            const auto amount = getDetailsAmount();
            const auto compactHero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.47f));
            const auto expandedHero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.28f));
            const auto hero = halftime_card_layout::interpolate (compactHero, expandedHero, amount);
            viz.setBounds (hero.reduced (2));

            const auto compactGrid = area.withTrimmedLeft (compactHero.getWidth() + 8);
            const auto expandedGrid = area.withTrimmedLeft (expandedHero.getWidth() + 8);
            std::array<juce::Rectangle<int>, 4> compactCells;
            std::array<juce::Rectangle<int>, 8> expandedCells;
            for (int i = 0; i < 4; ++i)
                compactCells[(size_t) i] = halftime_card_layout::gridCell (
                    compactGrid, i % 2, i / 2, 2, 2);
            for (int i = 0; i < 8; ++i)
                expandedCells[(size_t) i] = halftime_card_layout::gridCell (
                    expandedGrid, i % 4, i / 4, 4, 2);

            const auto knobSize = juce::roundToInt (48.0f - amount * 9.0f);
            placeKnob (speed, halftime_card_layout::interpolate (
                                 compactCells[0], expandedCells[0], amount), knobSize);
            placeKnob (bars, halftime_card_layout::interpolate (
                                compactCells[1], expandedCells[2], amount), knobSize);
            placeKnob (mix, halftime_card_layout::interpolate (
                               compactCells[2], expandedCells[4], amount), knobSize);
            placeKnob (window, expandedCells[1], 39);
            placeKnob (smooth, expandedCells[3], 39);

            const auto syncCell = halftime_card_layout::interpolate (
                compactCells[3], expandedCells[5], amount);
            sync.setBounds (syncCell.withSizeKeepingCentre (
                juce::jlimit (56, 82, syncCell.getWidth() - 8), 22));
        }

        void cardDetailsChanged() override
        {
            updateDetailControls();
        }

        void updateDetailControls()
        {
            const auto amount = getDetailsAmount();
            const auto visible = shouldShowDetailControls();
            for (auto* control : { &window, &smooth })
            {
                setControlVisible (*control, visible);
                setControlAlpha (*control, amount);
                control->setInterceptsMouseClicks (amount > 0.94f, false);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HalftimePanel)
    };
}
