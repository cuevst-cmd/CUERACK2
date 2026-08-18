#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"

namespace cue
{
    // API 2500-inspired: stepped ratio/attack, knee, Thrust, NEW/OLD topology.
    // Live gain-reduction LED meter fed by the processor.
    class CompressorPanel final : public ModulePanel,
                                  private juce::Timer
    {
    public:
        explicit CompressorPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "COMPRESSOR", pid::compOn, colours::cueMid) {}

        void setGRSource (std::function<float()> sourceDb)   // negative dB from processor
        {
            grSource = std::move (sourceDb);
            startTimerHz (30);
        }

    private:
        juce::Slider& thresh  { addKnob (pid::compThresh,  "THRESH", " DB") };
        juce::Slider& ratio   { addChoiceKnob (pid::compRatio,  "RATIO",  compRatios) };
        juce::Slider& attack  { addChoiceKnob (pid::compAttack, "ATTACK", compAttacks, " MS") };
        juce::Slider& release { addKnob (pid::compRelease, "RELEASE", " S", 2) };
        juce::Slider& makeup  { addKnob (pid::compMakeup,  "MAKEUP", " DB") };
        juce::Slider& mix     { addKnob (pid::compMix,     "MIX", " %", 0) };
        juce::Slider& knee    { addChoiceKnob (pid::compKnee,   "KNEE",   compKnees) };
        juce::Slider& thrust  { addChoiceKnob (pid::compThrust, "THRUST", compThrusts) };
        juce::ToggleButton& oldMode { addToggle (pid::compType, "OLD (FB)") };

        juce::Rectangle<int> meterRect;
        std::function<float()> grSource;
        float dispGr = 0.0f;   // displayed gain reduction, positive dB

        void timerCallback() override
        {
            const auto target = grSource != nullptr ? juce::jmax (0.0f, -grSource()) : 0.0f;
            const auto next   = juce::jmax (target, dispGr - 0.9f);   // fast rise, ~27 dB/s fall
            if (! juce::approximatelyEqual (next, dispGr))
            {
                dispGr = next;
                repaint (meterRect);
            }
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            const int meterH = juce::jlimit (24, 44, juce::roundToInt ((float) area.getHeight() * 0.16f));
            meterRect = area.removeFromBottom (meterH);

            const int row3H = juce::jlimit (44, 84, juce::roundToInt ((float) area.getHeight() * 0.35f));
            auto row3 = area.removeFromBottom (row3H);

            const int h2 = area.getHeight() / 2;
            auto row1    = area.removeFromTop (h2);
            auto row2    = area;

            const int colW = row1.getWidth() / 3;
            placeKnob (thresh,  row1.removeFromLeft (colW), 56);
            placeKnob (ratio,   row1.removeFromLeft (colW), 56);
            placeKnob (attack,  row1, 56);
            placeKnob (release, row2.removeFromLeft (colW), 56);
            placeKnob (makeup,  row2.removeFromLeft (colW), 56);
            placeKnob (mix,     row2, 56);

            placeKnob (knee,   row3.removeFromLeft (colW), 42);
            placeKnob (thrust, row3.removeFromLeft (colW), 42);
            oldMode.setBounds (row3.reduced (4, 0).withSizeKeepingCentre (juce::jmin (colW - 8, 100), 18));
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (meterRect.getWidth() < 40 || meterRect.getHeight() < 12)
                return;

            auto r = meterRect.toFloat().reduced (6.0f, 4.0f);

            if (r.getWidth() > 80.0f)
            {
                g.setColour (colours::creamDim);
                g.setFont (monoFont (9.0f));
                g.drawText ("GR", r.removeFromLeft (20.0f), juce::Justification::centredLeft, false);
            }

            // Live gain-reduction LEDs
            static const float ledDb[8] { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 9.0f, 12.0f };
            const bool showGear = (r.getWidth() > 170.0f);
            auto ledArea = showGear ? r.removeFromLeft (r.getWidth() - 36.0f) : r;
            const float ledR = juce::jlimit (2.5f, 4.0f, ledArea.getHeight() * 0.35f);

            for (int i = 0; i < 8; ++i)
            {
                const auto cx  = ledArea.getX() + ((float) i + 0.5f) / 8.0f * ledArea.getWidth();
                const auto cy  = ledArea.getCentreY();
                const auto lit = dispGr >= ledDb[i];

                g.setColour (colours::slot);
                g.fillEllipse (cx - ledR, cy - ledR, ledR * 2.0f, ledR * 2.0f);
                if (lit)
                {
                    g.setColour (getAccent());
                    g.fillEllipse (cx - ledR * 0.75f, cy - ledR * 0.75f, ledR * 1.5f, ledR * 1.5f);
                }
                g.setColour (lit ? getAccent() : colours::creamDim.withAlpha (0.5f));
                g.drawEllipse (cx - ledR, cy - ledR, ledR * 2.0f, ledR * 2.0f, 1.0f);
            }

            // Small gear (nod to the reference panel)
            if (showGear && r.getWidth() > 20.0f)
            {
                const auto gc = juce::Point<float> (r.getRight() - 14.0f, r.getCentreY());
                g.setColour (colours::creamDim.withAlpha (0.8f));
                const float gr = juce::jlimit (8.0f, 13.0f, r.getHeight() * 0.45f);
                g.drawEllipse (gc.x - gr, gc.y - gr, gr * 2.0f, gr * 2.0f, 1.2f);
                g.drawEllipse (gc.x - gr * 0.45f, gc.y - gr * 0.45f, gr * 0.9f, gr * 0.9f, 1.0f);
                for (int i = 0; i < 8; ++i)
                {
                    const auto a  = (float) i * juce::MathConstants<float>::twoPi / 8.0f;
                    const auto p1 = gc.getPointOnCircumference (gr, a);
                    const auto p2 = gc.getPointOnCircumference (gr + 2.5f, a);
                    g.drawLine ({ p1, p2 }, 1.6f);
                }
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompressorPanel)
    };
}
