#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <cmath>

namespace cue
{
    // ========================================================================
    // Analog VU Gain Reduction Meter with authentic ballistics, curved dial,
    // illuminated backplate, precision needle, and digital GR readout.
    // ========================================================================
    class VuMeter final : public juce::Component,
                          private juce::Timer
    {
    public:
        explicit VuMeter (juce::Colour accentColour) : accent (accentColour)
        {
            setInterceptsMouseClicks (false, false);
            startTimerHz (60);   // 60 Hz for fluid analog needle physics
        }

        void setGRSource (std::function<float()> src)
        {
            grSource = std::move (src);
        }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
            if (bounds.getWidth() < 40.0f || bounds.getHeight() < 24.0f)
                return;

            // ---- 1. Bezel & Housing ----------------------------------------
            g.setColour (colours::slot);
            g.fillRoundedRectangle (bounds, 5.0f);

            // Subtle warm backlit glow on the dial face
            const auto glowCenter = juce::Point<float> (bounds.getCentreX(), bounds.getY() + bounds.getHeight() * 0.40f);
            juce::ColourGradient dialGlow (colours::panelHi.withAlpha (0.75f), glowCenter.x, glowCenter.y,
                                          colours::slot, glowCenter.x, bounds.getBottom(), true);
            g.setGradientFill (dialGlow);
            g.fillRoundedRectangle (bounds.reduced (1.0f), 4.0f);

            g.setColour (colours::line.withAlpha (0.7f));
            g.drawRoundedRectangle (bounds, 5.0f, 1.0f);

            // ---- 2. Scale Geometry -----------------------------------------
            // Pivot is located below the meter bottom to give a graceful wide arc
            const auto pivot = juce::Point<float> (bounds.getCentreX(), bounds.getBottom() + bounds.getHeight() * 0.35f);
            const float needleLen = bounds.getHeight() * 1.14f;
            const float arcRadius = needleLen - 12.0f;

            // Arc span: 0 dB GR (rest) is on the right (+0.56 rad), 20 dB GR is on the left (-0.56 rad)
            const float startAngle =  0.56f;
            const float endAngle   = -0.56f;

            // Non-linear power mapping for realistic analog VU meter spacing
            const auto grToAngle = [=] (float db)
            {
                const float frac = std::pow (juce::jlimit (0.0f, 20.0f, db) / 20.0f, 0.65f);
                return startAngle - frac * (startAngle - endAngle);
            };

            // ---- 3. Scale Arcs ---------------------------------------------
            // Main arc (0 to 10 dB) in cream, Warning arc (10 to 20 dB) in ember
            const float a0  = grToAngle (0.0f);
            const float a10 = grToAngle (10.0f);
            const float a20 = grToAngle (20.0f);

            juce::Path normalArc;
            normalArc.addCentredArc (pivot.x, pivot.y, arcRadius, arcRadius, 0.0f, a10, a0, true);
            g.setColour (colours::cream.withAlpha (0.45f));
            g.strokePath (normalArc, juce::PathStrokeType (1.4f));

            juce::Path heavyArc;
            heavyArc.addCentredArc (pivot.x, pivot.y, arcRadius, arcRadius, 0.0f, a20, a10, true);
            g.setColour (colours::cueEmber.withAlpha (0.90f));
            g.strokePath (heavyArc, juce::PathStrokeType (2.2f));

            // ---- 4. Ticks and Labels ---------------------------------------
            struct Tick { float db; bool major; };
            static const Tick ticks[] = {
                { 0.0f, true },  { 1.0f, true },  { 2.0f, true },  { 3.0f, true },
                { 4.0f, false }, { 5.0f, true },  { 7.0f, true },  { 10.0f, true },
                { 15.0f, true }, { 20.0f, true }
            };

            const bool showLabels = (bounds.getHeight() > 50.0f && bounds.getWidth() > 140.0f);
            const float tickFontH = juce::jlimit (6.5f, 8.5f, bounds.getHeight() * 0.12f);
            g.setFont (monoFont (tickFontH));

            for (const auto& t : ticks)
            {
                const float a = grToAngle (t.db);
                const float tickLen = t.major ? 6.5f : 3.5f;
                const auto pOuter = pivot.getPointOnCircumference (arcRadius, a);
                const auto pInner = pivot.getPointOnCircumference (arcRadius - tickLen, a);

                const bool isHeavy = (t.db >= 10.0f);
                g.setColour (isHeavy ? colours::cueEmber : colours::cream.withAlpha (t.major ? 0.90f : 0.45f));
                g.drawLine (pInner.x, pInner.y, pOuter.x, pOuter.y, t.major ? 1.3f : 0.9f);

                if (t.major && showLabels)
                {
                    const auto pText = pivot.getPointOnCircumference (arcRadius - 15.0f, a);
                    juce::String labelStr = (t.db == 0.0f ? "0" : juce::String ((int) t.db));
                    g.drawText (labelStr, (int) (pText.x - 10.0f), (int) (pText.y - 5.0f), 20, 10,
                                juce::Justification::centred, false);
                }
            }

            // ---- 5. Badge & Header -----------------------------------------
            if (bounds.getHeight() > 42.0f)
            {
                g.setColour (colours::creamDim.withAlpha (0.70f));
                g.setFont (monoFont (juce::jlimit (7.0f, 9.5f, bounds.getHeight() * 0.13f), true));
                g.drawText ("GAIN REDUCTION", bounds.withHeight (bounds.getHeight() * 0.32f).toNearestInt(),
                            juce::Justification::centred, false);
            }

            // ---- 6. Needle with Drop Shadow --------------------------------
            const float curAngle = grToAngle (dispGr);
            const auto needleStart = pivot.getPointOnCircumference (12.0f, curAngle);
            const auto needleEnd   = pivot.getPointOnCircumference (needleLen, curAngle);

            // Drop shadow
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawLine (needleStart.x + 1.5f, needleStart.y + 1.5f,
                        needleEnd.x + 1.5f, needleEnd.y + 1.5f, 1.6f);

            // Needle body
            g.setColour (colours::cream);
            g.drawLine (needleStart.x, needleStart.y, needleEnd.x, needleEnd.y, 1.4f);

            // Colored tip (accent / amber)
            const auto tipStart = pivot.getPointOnCircumference (needleLen - 9.0f, curAngle);
            g.setColour (dispGr > 10.0f ? colours::cueEmber : accent);
            g.drawLine (tipStart.x, tipStart.y, needleEnd.x, needleEnd.y, 1.8f);

            // ---- 7. Pivot Hub Cap ------------------------------------------
            g.setColour (colours::dark);
            g.fillEllipse (pivot.x - 7.0f, pivot.y - 7.0f, 14.0f, 14.0f);
            g.setColour (colours::creamDim.withAlpha (0.8f));
            g.drawEllipse (pivot.x - 7.0f, pivot.y - 7.0f, 14.0f, 14.0f, 1.0f);
            g.setColour (colours::cream);
            g.fillEllipse (pivot.x - 2.0f, pivot.y - 2.0f, 4.0f, 4.0f);

            // ---- 8. Digital GR Badge (Lower Right) -------------------------
            if (bounds.getWidth() > 120.0f && bounds.getHeight() > 38.0f)
            {
                const juce::Rectangle<int> badge (getLocalBounds().getRight() - 56,
                                                  getLocalBounds().getBottom() - 18, 50, 14);
                g.setColour (colours::slot.withAlpha (0.85f));
                g.fillRoundedRectangle (badge.toFloat(), 3.0f);
                g.setColour (colours::line.withAlpha (0.5f));
                g.drawRoundedRectangle (badge.toFloat(), 3.0f, 1.0f);

                g.setFont (monoFont (8.5f, true));
                g.setColour (dispGr > 0.1f ? (dispGr > 10.0f ? colours::cueEmber : colours::cream) : colours::creamDim);
                const juce::String valStr = dispGr < 0.1f ? "0.0 DB"
                                                         : "-" + juce::String (dispGr, 1) + " DB";
                g.drawText (valStr, badge, juce::Justification::centred, false);
            }

            // ---- 9. Glass Reflection ---------------------------------------
            juce::Path glass;
            glass.startNewSubPath (bounds.getX(), bounds.getY());
            glass.lineTo (bounds.getRight(), bounds.getY());
            glass.lineTo (bounds.getX(), bounds.getY() + bounds.getHeight() * 0.65f);
            glass.closeSubPath();
            g.setColour (colours::cream.withAlpha (0.025f));
            g.fillPath (glass);
        }

    private:
        void timerCallback() override
        {
            const float targetGr = grSource != nullptr ? juce::jmax (0.0f, -grSource()) : 0.0f;

            // Analog VU ballistics: snappy attack, smooth natural return
            const float speed = (targetGr > dispGr) ? 0.38f : 0.14f;
            const float next = dispGr + (targetGr - dispGr) * speed;

            if (std::abs (next - dispGr) > 0.005f || next > 0.01f || targetGr > 0.01f)
            {
                dispGr = next;
                repaint();
            }
        }

        std::function<float()> grSource;
        juce::Colour accent;
        float dispGr = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VuMeter)
    };

    // ========================================================================
    // CompressorPanel — API 2500-inspired analog dynamics module.
    // Top: Analog VU Gain Reduction Meter.
    // Row 1 (Core Dynamics): THRESH | RATIO | ATTACK | RELEASE
    // Row 2 (Tone, Topology & Output): KNEE | THRUST | OLD (FB) | MAKEUP | MIX
    // ========================================================================
    class CompressorPanel final : public ModulePanel
    {
    public:
        explicit CompressorPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "COMPRESSOR", pid::compOn, colours::cueMid)
        {
            addAndMakeVisible (vuMeter);
        }

        void setGRSource (std::function<float()> sourceDb)   // negative dB from processor
        {
            vuMeter.setGRSource (std::move (sourceDb));
        }

    private:
        // Dynamics / Detection
        juce::Slider& thresh  { addKnob (pid::compThresh,  "THRESH", " DB") };
        juce::Slider& ratio   { addChoiceKnob (pid::compRatio,  "RATIO",  compRatios) };
        juce::Slider& attack  { addChoiceKnob (pid::compAttack, "ATTACK", compAttacks, " MS") };
        juce::Slider& release { addKnob (pid::compRelease, "RELEASE", " S", 2) };

        // Tone & Topology
        juce::Slider& knee    { addChoiceKnob (pid::compKnee,   "KNEE",   compKnees) };
        juce::Slider& thrust  { addChoiceKnob (pid::compThrust, "THRUST", compThrusts) };
        juce::ToggleButton& oldMode { addToggle (pid::compType, "OLD (FB)") };

        // Output & Blend
        juce::Slider& makeup  { addKnob (pid::compMakeup,  "MAKEUP", " DB") };
        juce::Slider& mix     { addKnob (pid::compMix,     "MIX", " %", 0) };

        VuMeter vuMeter { colours::cueMid };

        void layoutContent (juce::Rectangle<int> area) override
        {
            // Top Section: Analog VU Meter
            const int vuH = juce::jlimit (56, 130, juce::roundToInt ((float) area.getHeight() * 0.38f));
            vuMeter.setBounds (area.removeFromTop (vuH).reduced (2, 0));
            area.removeFromTop (2);

            // Two control rows below the VU Meter
            const int h2 = area.getHeight() / 2;
            auto row1 = area.removeFromTop (h2);
            auto row2 = area;

            // Row 1: Core Dynamics (4 columns)
            const int colW1 = row1.getWidth() / 4;
            placeKnob (thresh,  row1.removeFromLeft (colW1), 52);
            placeKnob (ratio,   row1.removeFromLeft (colW1), 52);
            placeKnob (attack,  row1.removeFromLeft (colW1), 52);
            placeKnob (release, row1, 52);

            // Row 2: 5 columns: [ KNEE ] [ THRUST ] [ OLD (FB) ] [ MAKEUP ] [ MIX ]
            const int colW2 = row2.getWidth() / 5;
            placeKnob (knee,   row2.removeFromLeft (colW2), 44);
            placeKnob (thrust, row2.removeFromLeft (colW2), 44);

            auto toggleCell = row2.removeFromLeft (colW2);
            const int toggleW = juce::jmin (colW2 - 4, 80);
            const int toggleH = juce::jlimit (16, 22, toggleCell.getHeight() / 3);
            oldMode.setBounds (toggleCell.withSizeKeepingCentre (toggleW, toggleH));

            placeKnob (makeup, row2.removeFromLeft (colW2), 52);
            placeKnob (mix,    row2, 52);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompressorPanel)
    };
}
