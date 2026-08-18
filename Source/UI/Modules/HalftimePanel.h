#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"

namespace cue
{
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
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (6.0f, 2.0f);
            if (b.getWidth() < 36.0f || b.getHeight() < 18.0f)
                return;

            const auto mix     = get (pid::htMix) * 0.01f;
            const auto quarter = get (pid::htSpeed) > 0.5f;
            const auto stretch = quarter ? 4.0f : 2.0f;
            const auto alpha   = 0.35f + 0.6f * mix;

            auto lanes = b;
            auto top    = lanes.removeFromTop (lanes.getHeight() * 0.5f).reduced (0.0f, 2.0f);
            auto bottom = lanes.reduced (0.0f, 2.0f);

            g.setColour (colours::creamDim.withAlpha (0.3f));
            g.drawLine (b.getX(), b.getCentreY(), b.getRight(), b.getCentreY(), 1.0f);

            if (b.getHeight() > 30.0f)
            {
                g.setFont (monoFont (8.0f));
                g.setColour (colours::creamDim);
                g.drawText ("IN",  (int) b.getX() - 2, (int) top.getY() - 2, 20, 9, juce::Justification::left, false);
                g.drawText ("OUT", (int) b.getX() - 2, (int) bottom.getY() - 2, 22, 9, juce::Justification::left, false);
            }

            const auto k = juce::MathConstants<float>::twoPi * 5.0f / b.getWidth();

            drawWave (g, top,    k,           phase,           colours::cueIce.withAlpha (alpha * 0.8f));
            drawWave (g, bottom, k / stretch, phase / stretch, colours::cueIce.withAlpha (alpha));

            // grain-window tick sweeping the OUT lane
            const auto tickX = bottom.getX() + std::fmod (phase * 14.0f, bottom.getWidth());
            g.setColour (colours::cueIce.withAlpha (0.5f * alpha));
            g.drawLine (tickX, bottom.getY(), tickX, bottom.getBottom(), 1.0f);
        }

    private:
        void drawWave (juce::Graphics& g, juce::Rectangle<float> lane, float k,
                       float ph, juce::Colour c) const
        {
            juce::Path p;
            const auto cy = lane.getCentreY();
            const auto amp = lane.getHeight() * 0.42f;
            for (int i = 0; i <= 90; ++i)
            {
                const auto x = lane.getX() + lane.getWidth() * (float) i / 90.0f;
                const auto y = cy + amp * std::sin (k * (x - lane.getX()) - ph * 9.0f);
                i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
            }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }

        void timerCallback() override
        {
            phase += 1.0f / 30.0f;
            if (phase > 4000.0f)
                phase = 0.0f;
            repaint();
        }

        float get (const char* paramID) const
        {
            if (auto* raw = apvts.getRawParameterValue (paramID))
                return raw->load();
            return 0.0f;
        }

        juce::AudioProcessorValueTreeState& apvts;
        float phase = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HalftimeViz)
    };

    //==========================================================================
    class HalftimePanel final : public ModulePanel
    {
    public:
        explicit HalftimePanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "HALFTIME", pid::htOn, colours::cueIce)
        {
            addAndMakeVisible (viz);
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
            const int vizH = juce::jlimit (30, 110, juce::roundToInt ((float) area.getHeight() * 0.32f));
            viz.setBounds (area.removeFromTop (vizH));

            const int toggleH = juce::jlimit (14, 20, juce::roundToInt ((float) area.getHeight() * 0.12f));
            sync.setBounds (area.removeFromTop (toggleH).reduced (4, 0));

            auto row1 = area.removeFromTop (area.getHeight() / 2);
            const int c3 = row1.getWidth() / 3;
            placeKnob (speed,  row1.removeFromLeft (c3), 48);
            placeKnob (window, row1.removeFromLeft (c3), 48);
            placeKnob (bars,   row1, 48);
            const int c2b = area.getWidth() / 2;
            placeKnob (smooth, area.removeFromLeft (c2b), 48);
            placeKnob (mix,    area, 48);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HalftimePanel)
    };
}
