#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <array>
#include <atomic>
#include <cmath>

namespace cue
{
    namespace amp_card_layout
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
    // AmpCabinetVisualizer — an audio-reactive 4x12 cabinet behind woven
    // grille cloth. Speaker excursion follows the editor's level feed while
    // drive/preset determine tube heat and cabinet colour.
    // ========================================================================
    class AmpCabinetVisualizer final : public juce::Component,
                                       private juce::Timer
    {
    public:
        explicit AmpCabinetVisualizer (juce::AudioProcessorValueTreeState& s) : apvts (s)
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

        void setLevel (float newLevel)
        {
            targetLevel.store (juce::jlimit (0.0f, 1.0f, newLevel), std::memory_order_relaxed);
        }

        void paint (juce::Graphics& g) override
        {
            auto cabinet = getLocalBounds().toFloat().reduced (0.5f);
            if (cabinet.getWidth() < 80.0f || cabinet.getHeight() < 26.0f)
                return;

            const auto preset = juce::jlimit (0, ampPresets.size() - 1,
                                              juce::roundToInt (get (pid::ampPreset)));
            const auto drive = juce::jlimit (0.0f, 1.0f, get (pid::ampDrive) / 36.0f);
            const auto wet = juce::jlimit (0.0f, 1.0f, get (pid::ampMix) / 100.0f);
            const auto enabled = get (pid::ampOn) > 0.5f;
            const auto signal = enabled ? level : level * 0.10f;
            const auto movement = juce::jlimit (0.0f, 1.0f,
                0.10f + signal * 0.72f + transient * 0.32f);
            const auto heat = juce::jlimit (0.0f, 1.0f,
                (enabled ? 0.16f : 0.035f) + drive * 0.60f + signal * 0.24f);

            const auto cloth = clothColour (preset);
            g.setColour (cloth);
            g.fillRoundedRectangle (cabinet, 3.0f);

            auto grille = cabinet.reduced (8.0f, 4.0f);
            g.setColour (juce::Colour (0xff05080d));
            g.fillRoundedRectangle (grille, 2.5f);

            // The activity wash is intentionally dynamic; the cabinet itself
            // remains a flat neutral surface.
            juce::ColourGradient valveWash (colours::cueYellow.withAlpha (0.08f + 0.24f * heat),
                                             grille.getCentreX(), grille.getBottom(),
                                             colours::cueYellow.withAlpha (0.0f),
                                             grille.getCentreX(), grille.getY(), true);
            g.setGradientFill (valveWash);
            g.fillRoundedRectangle (grille, 2.5f);

            const int speakerCount = grille.getWidth() >= 500.0f ? 4 : 2;
            const auto radius = juce::jmin (grille.getHeight() * 0.46f,
                                            grille.getWidth() / ((float) speakerCount * 2.65f));
            for (int speaker = 0; speaker < speakerCount; ++speaker)
            {
                const auto cx = grille.getX()
                    + grille.getWidth() * ((float) speaker + 0.5f) / (float) speakerCount;
                const auto phaseOffset = (float) speaker * 1.37f;
                const auto wobble = 0.5f + 0.5f * std::sin (phase * (2.2f + 0.11f * speaker)
                                                           + phaseOffset);
                const auto excursion = movement * (0.76f + 0.24f * wobble);
                const auto cy = grille.getCentreY() + (wobble - 0.5f) * excursion * 1.2f;
                drawSpeaker (g, { cx, cy }, radius, excursion, wet);
            }

            // One uniform grille pattern keeps the cabinet readable without
            // directional highlights or material shading.
            g.saveState();
            g.reduceClipRegion (grille.toNearestInt());
            for (float x = grille.getX(); x <= grille.getRight(); x += 7.0f)
            {
                g.setColour (juce::Colour (0xff3b485b).withAlpha (0.22f));
                g.drawVerticalLine (juce::roundToInt (x), grille.getY(), grille.getBottom());
            }
            g.restoreState();

            g.setColour (juce::Colour (0xff354154));
            g.drawRoundedRectangle (grille, 2.5f, 1.1f);
            g.setColour (colours::cueYellow.withAlpha (0.54f));
            g.drawRoundedRectangle (cabinet.reduced (2.5f), 3.0f, 0.8f);

            // Small maker's badge and live pilot lamp keep the CUE identity.
            const auto badgeW = juce::jlimit (72.0f, 116.0f, grille.getWidth() * 0.13f);
            auto badge = juce::Rectangle<float> (0.0f, 0.0f, badgeW, 16.0f)
                             .withCentre (grille.getCentre());
            g.setColour (juce::Colour (0xff05080d).withAlpha (0.94f));
            g.fillRoundedRectangle (badge, 2.0f);
            g.setColour (colours::cueYellow.withAlpha (0.88f));
            g.drawRoundedRectangle (badge, 2.0f, 0.8f);
            g.setFont (monoFont (8.3f, true));
            g.setColour (juce::Colour (0xfff4f7fb).withAlpha (0.90f));
            g.drawText ("CUE  /  4x12", badge.toNearestInt(), juce::Justification::centred, false);

            const auto lampX = grille.getRight() - 9.0f;
            const auto lampY = grille.getY() + 8.0f;
            juce::ColourGradient lampGlow (colours::cueYellow.withAlpha (0.25f + 0.42f * heat),
                                            lampX, lampY,
                                            colours::cueYellow.withAlpha (0.0f),
                                            lampX + 9.0f, lampY, true);
            g.setGradientFill (lampGlow);
            g.fillEllipse (lampX - 8.0f, lampY - 8.0f, 16.0f, 16.0f);
            g.setColour ((enabled ? colours::cueYellow : juce::Colour (0xff354154))
                             .withAlpha (0.62f + 0.30f * heat));
            g.fillEllipse (lampX - 2.8f, lampY - 2.8f, 5.6f, 5.6f);
            g.setColour (juce::Colours::white.withAlpha (enabled ? 0.58f : 0.12f));
            g.fillEllipse (lampX - 1.4f, lampY - 1.5f, 1.7f, 1.7f);
        }

    private:
        static juce::Colour clothColour (int preset)
        {
            switch (preset)
            {
                case 0:  return juce::Colour (0xff20252d);
                case 1:  return juce::Colour (0xff171c24);
                case 2:  return juce::Colour (0xff272d36);
                case 3:  return juce::Colour (0xff1b2028);
                case 4:  return juce::Colour (0xff2b313a);
                default: return juce::Colour (0xff12161d);
            }
        }

        static void drawSpeaker (juce::Graphics& g, juce::Point<float> centre,
                                 float radius, float excursion, float wet)
        {
            g.setColour (juce::Colour (0xff05080d));
            g.fillEllipse (centre.x - radius, centre.y - radius,
                           radius * 2.0f, radius * 2.0f);
            g.setColour (juce::Colour (0xff354154).withAlpha (0.70f));
            g.drawEllipse (centre.x - radius * 0.91f, centre.y - radius * 0.91f,
                           radius * 1.82f, radius * 1.82f, 1.2f);

            const auto coneRadius = radius * (0.76f + 0.025f * excursion);
            g.setColour (juce::Colour (0xff1d2736));
            g.fillEllipse (centre.x - coneRadius, centre.y - coneRadius,
                           coneRadius * 2.0f, coneRadius * 2.0f);

            const auto dustRadius = radius * (0.27f + 0.035f * excursion);
            g.setColour (juce::Colour (0xff354154));
            g.fillEllipse (centre.x - dustRadius, centre.y - dustRadius,
                           dustRadius * 2.0f, dustRadius * 2.0f);
            g.setColour (colours::cueYellow.withAlpha ((0.08f + 0.18f * wet) * excursion));
            g.drawEllipse (centre.x - coneRadius * 0.92f, centre.y - coneRadius * 0.92f,
                           coneRadius * 1.84f, coneRadius * 1.84f, 1.0f + excursion);
        }

        void timerCallback() override
        {
            if (! shouldAnimate())
            {
                lastFrameMs = 0.0;
                return;
            }

            const auto enabled = get (pid::ampOn) > 0.5f;
            if (! enabled && level < 0.001f && transient < 0.001f)
            {
                lastFrameMs = 0.0;
                return;
            }

            const auto nowMs = juce::Time::getMillisecondCounterHiRes();
            const auto dt = lastFrameMs > 0.0
                ? (float) juce::jlimit (0.0, 0.10, (nowMs - lastFrameMs) * 0.001)
                : 1.0f / 24.0f;
            lastFrameMs = nowMs;

            const auto target = enabled ? targetLevel.load (std::memory_order_relaxed) : 0.0f;
            const auto previous = level;
            const auto response = target > level ? 13.0f : 2.4f;
            level += (target - level) * juce::jmin (1.0f, response * dt);
            transient = juce::jmax (transient * std::exp (-dt / 0.16f),
                                    juce::jlimit (0.0f, 1.0f, (level - previous) * 5.5f));
            phase += dt;
            if (phase > 4000.0f)
                phase = std::fmod (phase, 4000.0f);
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
        std::atomic<float> targetLevel { 0.0f };
        float level = 0.0f, transient = 0.0f, phase = 0.0f;
        double lastFrameMs = 0.0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpCabinetVisualizer)
    };

    // ========================================================================
    // AmpPanel — a compact guitar head sitting over its speaker cabinet.
    // ========================================================================
    class AmpPanel final : public ModulePanel
    {
    public:
        explicit AmpPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "AMP", pid::ampOn, colours::cueYellow)
        {
            addAndMakeVisible (cabinet);
            cabinet.toBack();

            bassK.setTooltip ("Low-frequency tone control");
            midK.setTooltip ("Midrange tone control");
            trebK.setTooltip ("High-frequency tone control");
            updateDetailControls();
            enableDetailsMode();
        }

        void setLevel (float newLevel) { cabinet.setLevel (newLevel); }

    private:
        juce::Slider& preset { addChoiceKnob (pid::ampPreset, "AMP", ampPresets) };
        juce::Slider& drive  { addKnob (pid::ampDrive, "GAIN", " DB") };
        juce::Slider& bassK  { addKnob (pid::ampBass, "BASS", " DB") };
        juce::Slider& midK   { addKnob (pid::ampMid, "MIDDLE", " DB") };
        juce::Slider& trebK  { addKnob (pid::ampTreble, "TREBLE", " DB") };
        juce::Slider& level  { addKnob (pid::ampLevel, "MASTER", " DB") };
        juce::Slider& mix    { addKnob (pid::ampMix, "BLEND", " %", 0) };

        AmpCabinetVisualizer cabinet { apvts };

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 120 || area.getHeight() < 48)
                return;

            const auto amount = getDetailsAmount();
            const auto compactHero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.49f));
            const auto expandedHero = area.withWidth (juce::roundToInt ((float) area.getWidth() * 0.28f));
            const auto hero = amp_card_layout::interpolate (compactHero, expandedHero, amount);
            cabinet.setBounds (hero.reduced (2));

            const auto compactGrid = area.withTrimmedLeft (compactHero.getWidth() + 8);
            const auto expandedGrid = area.withTrimmedLeft (expandedHero.getWidth() + 8);
            std::array<juce::Rectangle<int>, 4> compactCells;
            std::array<juce::Rectangle<int>, 8> expandedCells;
            for (int i = 0; i < 4; ++i)
                compactCells[(size_t) i] = amp_card_layout::gridCell (
                    compactGrid, i % 2, i / 2, 2, 2);
            for (int i = 0; i < 8; ++i)
                expandedCells[(size_t) i] = amp_card_layout::gridCell (
                    expandedGrid, i % 4, i / 4, 4, 2);

            const auto knobSize = juce::roundToInt (48.0f - amount * 9.0f);
            placeKnob (preset, amp_card_layout::interpolate (
                                  compactCells[0], expandedCells[0], amount), knobSize);
            placeKnob (drive, amp_card_layout::interpolate (
                                 compactCells[1], expandedCells[1], amount), knobSize);
            placeKnob (level, amp_card_layout::interpolate (
                                 compactCells[2], expandedCells[5], amount), knobSize);
            placeKnob (mix, amp_card_layout::interpolate (
                               compactCells[3], expandedCells[6], amount), knobSize);
            placeKnob (bassK, expandedCells[2], 39);
            placeKnob (midK, expandedCells[3], 39);
            placeKnob (trebK, expandedCells[4], 39);
        }

        void cardDetailsChanged() override
        {
            updateDetailControls();
        }

        void updateDetailControls()
        {
            const auto amount = getDetailsAmount();
            const auto visible = shouldShowDetailControls();
            for (auto* control : { &bassK, &midK, &trebK })
            {
                setControlVisible (*control, visible);
                setControlAlpha (*control, amount);
                control->setInterceptsMouseClicks (amount > 0.94f, false);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpPanel)
    };
}
