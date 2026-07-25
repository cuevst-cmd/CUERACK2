#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <cmath>

namespace cue
{
    // ========================================================================
    // ReverbSpace — the grille reimagined as a wide, interactive chamber.
    // Elliptical dot wavefronts continuously fill the display: horizontal
    // reach = SIZE, persistence = DECAY, softness = DAMP, brightness = MIX.
    // Drag inside it like an XY pad: horizontal = SIZE, vertical = DECAY.
    // ========================================================================
    class ReverbSpace final : public juce::Component,
                              private juce::Timer
    {
    public:
        explicit ReverbSpace (juce::AudioProcessorValueTreeState& s) : apvts (s)
        {
            sizeParam  = s.getParameter (pid::revSize);
            decayParam = s.getParameter (pid::revDecay);

            if (sizeParam != nullptr)
                sizeAtt = std::make_unique<juce::ParameterAttachment> (*sizeParam, [this] (float) { repaint(); });
            if (decayParam != nullptr)
                decayAtt = std::make_unique<juce::ParameterAttachment> (*decayParam, [this] (float) { repaint(); });

            startTimerHz (30);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (sizeAtt != nullptr)  sizeAtt->beginGesture();
            if (decayAtt != nullptr) decayAtt->beginGesture();
            applyDrag (e);
        }

        void mouseDrag (const juce::MouseEvent& e) override   { applyDrag (e); }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (sizeAtt != nullptr)  sizeAtt->endGesture();
            if (decayAtt != nullptr) decayAtt->endGesture();
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (1.0f);
            if (b.getWidth() < 40.0f || b.getHeight() < 28.0f)   // mid-animation / tiny panel
                return;

            const auto size01  = norm (pid::revSize)  / 100.0f;
            const auto decay01 = juce::jlimit (0.0f, 1.0f, (norm (pid::revDecay) - 0.1f) / 14.9f);
            const auto damp01  = norm (pid::revDamp)  / 100.0f;
            const auto mix01   = norm (pid::revMix)   / 100.0f;

            const auto accent = getParentAccent();
            const auto centre = b.getCentre();
            const auto maxRx  = b.getWidth()  * 0.5f - 7.0f;
            const auto maxRy  = b.getHeight() * 0.5f - 7.0f;
            const auto reachX = maxRx * (0.54f + 0.46f * size01);
            const auto reachY = maxRy * (0.72f + 0.28f * size01);
            const auto glow   = 0.30f + 0.70f * mix01;

            // The chamber surface is flat; only mix-driven signal activity
            // receives a soft halo.
            g.setColour (colours::slot);
            g.fillRoundedRectangle (b, 4.0f);

            juce::ColourGradient bloom (accent.withAlpha ((isLight() ? 0.07f : 0.12f) * glow),
                                        centre.x, centre.y,
                                        accent.withAlpha (0.0f), centre.x + maxRx, centre.y, true);
            g.setGradientFill (bloom);
            g.fillRoundedRectangle (b, 4.0f);

            // Faint perspective lines reinforce the sense of a long room.
            g.setColour (colours::creamDim.withAlpha (isLight() ? 0.08f : 0.055f));
            for (int division = 1; division < 8; ++division)
            {
                const auto x = b.getX() + b.getWidth() * (float) division / 8.0f;
                const auto pull = std::abs (x - centre.x) / juce::jmax (1.0f, maxRx);
                g.drawLine (x, b.getY() + 4.0f + 5.0f * pull,
                            x, b.getBottom() - 4.0f - 5.0f * pull, 0.65f);
            }

            // Emanating wavefronts span the full width instead of being
            // limited to a circle by the rack row's shallow height.
            constexpr int numRings = 8;
            for (int k = 0; k < numRings; ++k)
            {
                auto ring = std::fmod (phase + (float) k / (float) numRings, 1.0f);
                const auto rx = 4.0f + ring * reachX;
                const auto ry = 2.5f + ring * reachY;

                // decay controls how far a ring survives; damp softens dots
                auto alpha = (1.0f - ring) * (0.20f + 0.65f * std::pow (1.0f - ring, 1.0f + 3.0f * (1.0f - decay01)));
                alpha *= glow;
                if (alpha < 0.02f)
                    continue;

                g.setColour (accent.withAlpha (alpha));
                const auto dotR = 1.9f - 0.8f * damp01;
                const auto circumference = juce::MathConstants<float>::twoPi
                                           * std::sqrt ((rx * rx + ry * ry) * 0.5f);
                const int count = juce::jlimit (12, 132, (int) (circumference / 8.0f));
                for (int i = 0; i < count; ++i)
                {
                    const auto a = (float) i / (float) count * juce::MathConstants<float>::twoPi + ring * 0.8f;
                    const auto reflection = 1.0f + 0.025f * std::sin (a * 4.0f - phase * 9.0f);
                    const auto p = juce::Point<float> (centre.x + std::cos (a) * rx * reflection,
                                                       centre.y + std::sin (a) * ry * reflection);
                    g.fillEllipse (p.x - dotR, p.y - dotR, dotR * 2.0f, dotR * 2.0f);
                }
            }

            // Centre source and its mix-driven halo.
            const auto sourceGlow = 7.0f + 8.0f * mix01;
            juce::ColourGradient sourceBloom (accent.withAlpha (0.26f * glow), centre.x, centre.y,
                                               accent.withAlpha (0.0f), centre.x + sourceGlow, centre.y, true);
            g.setGradientFill (sourceBloom);
            g.fillEllipse (centre.x - sourceGlow, centre.y - sourceGlow,
                           sourceGlow * 2.0f, sourceGlow * 2.0f);
            g.setColour (colours::cream);
            g.fillEllipse (centre.x - 2.0f, centre.y - 2.0f, 4.0f, 4.0f);

            // XY marker: x = size, y = decay (top = long)
            const auto mx = b.getX() + 8.0f + size01 * (b.getWidth() - 16.0f);
            const auto my = b.getY() + 8.0f + (1.0f - decay01) * (b.getHeight() - 16.0f);
            g.setColour (colours::cream.withAlpha (0.85f));
            g.drawLine (mx - 5.0f, my, mx + 5.0f, my, 1.2f);
            g.drawLine (mx, my - 5.0f, mx, my + 5.0f, 1.2f);

            g.setColour (colours::line.interpolatedWith (accent, 0.30f));
            g.drawRoundedRectangle (b, 4.0f, 1.0f);
        }

    private:
        void timerCallback() override
        {
            if (! isShowing())
                return;

            const auto decay01 = juce::jlimit (0.0f, 1.0f, (norm (pid::revDecay) - 0.1f) / 14.9f);
            phase = std::fmod (phase + (0.012f + 0.010f * (1.0f - decay01)), 1.0f);
            repaint();
        }

        void applyDrag (const juce::MouseEvent& e)
        {
            const auto b  = getLocalBounds().toFloat().reduced (8.0f);
            const auto nx = juce::jlimit (0.0f, 1.0f, ((float) e.position.x - b.getX()) / b.getWidth());
            const auto ny = juce::jlimit (0.0f, 1.0f, ((float) e.position.y - b.getY()) / b.getHeight());

            if (sizeAtt != nullptr && sizeParam != nullptr)
                sizeAtt->setValueAsPartOfGesture (sizeParam->convertFrom0to1 (nx));
            if (decayAtt != nullptr && decayParam != nullptr)
                decayAtt->setValueAsPartOfGesture (decayParam->convertFrom0to1 (1.0f - ny));
        }

        float norm (const char* paramID) const
        {
            if (auto* raw = apvts.getRawParameterValue (paramID))
                return raw->load();
            return 0.0f;
        }

        juce::Colour getParentAccent() const   { return colours::cueGreen; }

        juce::AudioProcessorValueTreeState& apvts;
        juce::RangedAudioParameter* sizeParam = nullptr;
        juce::RangedAudioParameter* decayParam = nullptr;
        std::unique_ptr<juce::ParameterAttachment> sizeAtt, decayAtt;
        float phase = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverbSpace)
    };

    //==========================================================================
    class ReverbPanel final : public ModulePanel
    {
    public:
        explicit ReverbPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "REVERB", pid::revOn, colours::cueGreen)
        {
            addAndMakeVisible (space);

            predelay.setTooltip ("Delay before the reverb begins");
            width.setTooltip ("Stereo spread of the reverb field");

            updateDetailControls();
            enableDetailsMode();
        }

    private:
        juce::Slider& size     { addKnob (pid::revSize, "SIZE", " %", 0) };
        juce::Slider& decay    { addKnob (pid::revDecay, "DECAY", " S") };
        juce::Slider& damp     { addKnob (pid::revDamp, "DAMP", " %", 0) };
        juce::Slider& predelay { addKnob (pid::revPredelay, "PRE-DLY", " MS", 0) };
        juce::Slider& width    { addKnob (pid::revWidth, "WIDTH", " %", 0) };
        juce::Slider& mix      { addKnob (pid::revMix, "MIX", " %", 0) };

        ReverbSpace space { apvts };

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
                                               int row, int columns)
        {
            const auto left = grid.getX() + grid.getWidth() * column / columns;
            const auto right = grid.getX() + grid.getWidth() * (column + 1) / columns;
            const auto top = grid.getY() + grid.getHeight() * row / 2;
            const auto bottom = grid.getY() + grid.getHeight() * (row + 1) / 2;
            return { left, top, right - left, bottom - top };
        }

        void updateDetailControls()
        {
            const auto detail = getDetailsAmount();
            const auto visible = shouldShowDetailControls();
            for (auto* slider : { &predelay, &width })
            {
                setControlVisible (*slider, visible);
                setControlAlpha (*slider, detail);
                slider->setInterceptsMouseClicks (detail > 0.94f, false);
                slider->setWantsKeyboardFocus (detail > 0.94f);
            }
        }

        void cardDetailsChanged() override { updateDetailControls(); }

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 120 || area.getHeight() < 44)
                return;

            const auto detail = getDetailsAmount();
            const auto compactHero = area.withWidth (
                juce::roundToInt ((float) area.getWidth() * 0.44f));
            const auto expandedHero = area.withWidth (
                juce::roundToInt ((float) area.getWidth() * 0.29f));
            auto visual = interpolate (compactHero, expandedHero, detail);
            space.setBounds (visual.reduced (3, 2));

            auto compactGrid = area.withTrimmedLeft (compactHero.getWidth() + 8);
            auto expandedGrid = area.withTrimmedLeft (expandedHero.getWidth() + 8);

            const auto compactCell = gridCell (compactGrid, 0, 0, 2);
            const auto compactKnob = juce::jmin (50, juce::jmax (24,
                juce::jmin (compactCell.getWidth() - 6, compactCell.getHeight() - 16)));
            const auto expandedKnob = juce::jmin (40, juce::jmax (24,
                juce::jmin (gridCell (expandedGrid, 0, 0, 3).getWidth() - 6,
                            gridCell (expandedGrid, 0, 0, 3).getHeight() - 16)));
            const auto knobSize = juce::roundToInt ((float) compactKnob
                                                     + ((float) expandedKnob - (float) compactKnob) * detail);

            placeKnob (size, interpolate (gridCell (compactGrid, 0, 0, 2),
                                          gridCell (expandedGrid, 0, 0, 3), detail), knobSize);
            placeKnob (decay, interpolate (gridCell (compactGrid, 1, 0, 2),
                                           gridCell (expandedGrid, 1, 0, 3), detail), knobSize);
            placeKnob (damp, interpolate (gridCell (compactGrid, 0, 1, 2),
                                          gridCell (expandedGrid, 2, 0, 3), detail), knobSize);
            placeKnob (mix, interpolate (gridCell (compactGrid, 1, 1, 2),
                                         gridCell (expandedGrid, 2, 1, 3), detail), knobSize);

            placeKnob (predelay, gridCell (expandedGrid, 0, 1, 3), expandedKnob);
            placeKnob (width, gridCell (expandedGrid, 1, 1, 3), expandedKnob);
            updateDetailControls();
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverbPanel)
    };
}
