#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include "DSP/MeterProbe.h"

namespace cue
{
    // ========================================================================
    // Master: IN/OUT trims + the mastering meter suite:
    //   - peak L/R bars with peak-hold (dB scale, hot zone above -3)
    //   - LUFS momentary / short-term / integrated (BS.1770), RST resets
    //   - stereo correlation bar (-1 .. +1)
    // Fed by the editor via setMeterSource(); always in circuit.
    // ========================================================================
    class MasterPanel final : public ModulePanel,
                              private juce::Timer
    {
    public:
        explicit MasterPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "MASTER", nullptr, colours::cueWhite)
        {
            addAndMakeVisible (resetButton);
            resetButton.setButtonText ("RST");
            resetButton.onClick = [this]
            {
                if (onResetIntegrated != nullptr)
                    onResetIntegrated();
            };
        }

        void setMeterSource (std::function<dsp::MasterMeters()> source,
                             std::function<void()> resetIntegrated)
        {
            meterSource       = std::move (source);
            onResetIntegrated = std::move (resetIntegrated);
            startTimerHz (20);
        }

    private:
        juce::Slider& inTrim  { addKnob (pid::masterIn,  "IN", " DB") };
        juce::Slider& outTrim { addKnob (pid::masterOut, "OUT", " DB") };
        juce::TextButton resetButton;

        std::function<dsp::MasterMeters()> meterSource;
        std::function<void()> onResetIntegrated;

        dsp::MasterMeters meters;
        float holdL = 0.0f, holdR = 0.0f, barL = 0.0f, barR = 0.0f;
        juce::Rectangle<int> metersRect;

        void timerCallback() override
        {
            if (meterSource == nullptr)
                return;

            meters = meterSource();

            // bar ballistics: instant rise, smooth fall; peak-hold decays slowly
            barL = juce::jmax (meters.peakL, barL * 0.82f);
            barR = juce::jmax (meters.peakR, barR * 0.82f);
            holdL = juce::jmax (meters.peakL, holdL * 0.994f);
            holdR = juce::jmax (meters.peakR, holdR * 0.994f);

            repaint (metersRect);
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            auto knobs = area.removeFromBottom (86);
            const int c2 = knobs.getWidth() / 2;
            placeKnob (inTrim,  knobs.removeFromLeft (c2), 50);
            placeKnob (outTrim, knobs, 50);

            metersRect = area;

            // RST sits beside the LUFS-I row (right column, third line)
            const auto right = metersRect.withTrimmedLeft (metersRect.getWidth() / 2);
            resetButton.setBounds (right.getRight() - 36,
                                   metersRect.getY() + 14 + 3 * 22 - 2, 32, 16);
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (metersRect.getWidth() < 120 || metersRect.getHeight() < 120)
                return;

            auto r = metersRect.reduced (2, 4);

            // ---- peak bars (left half) -----------------------------------
            auto barsArea = r.removeFromLeft (r.getWidth() / 2).reduced (4, 0);
            auto scale = barsArea.removeFromRight (26);
            const auto barW = juce::jmax (10, (barsArea.getWidth() - 10) / 2);

            const auto dbToY = [&] (float db)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                return (float) barsArea.getBottom() - frac * (float) barsArea.getHeight();
            };

            const auto drawBar = [&] (juce::Rectangle<int> zone, float lin, float hold)
            {
                g.setColour (colours::slot);
                g.fillRect (zone);

                const auto db = juce::Decibels::gainToDecibels (lin, -60.0f);
                const auto y  = dbToY (db);

                auto fill = zone.toFloat().withTop (y);
                g.setColour (colours::cream.withAlpha (0.85f));
                g.fillRect (fill.withTop (juce::jmax (fill.getY(), dbToY (-3.0f))));
                g.setColour (colours::cueEmber);
                g.fillRect (fill.withBottom (dbToY (-3.0f)));
                if (fill.getY() > dbToY (-3.0f))
                {
                    g.setColour (colours::cream.withAlpha (0.85f));
                    g.fillRect (fill);
                }

                const auto holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
                g.setColour (holdDb > -1.0f ? colours::cueEmber : colours::cream);
                g.fillRect ((float) zone.getX(), dbToY (holdDb) - 1.0f, (float) zone.getWidth(), 2.0f);

                g.setColour (colours::line);
                g.drawRect (zone, 1);
            };

            auto zoneL = barsArea.removeFromLeft (barW);
            barsArea.removeFromLeft (6);
            auto zoneR = barsArea.removeFromLeft (barW);
            drawBar (zoneL, barL, holdL);
            drawBar (zoneR, barR, holdR);

            g.setFont (monoFont (8.5f));
            g.setColour (colours::creamDim);
            for (auto db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f })
                g.drawText (juce::String ((int) db), scale.getX() + 2, (int) dbToY (db) - 5, 24, 10,
                            juce::Justification::centredLeft, false);
            g.drawText ("L", zoneL.getX(), metersRect.getBottom() - 14, barW, 12, juce::Justification::centred, false);
            g.drawText ("R", zoneR.getX(), metersRect.getBottom() - 14, barW, 12, juce::Justification::centred, false);

            // ---- LUFS + correlation (right half) --------------------------
            auto right = r.reduced (4, 0);
            auto line = [&] (const juce::String& label, float lufs, int row)
            {
                const juce::Rectangle<int> rowRect (right.getX(), metersRect.getY() + 14 + row * 22,
                                                    right.getWidth(), 20);
                g.setFont (monoFont (9.5f));
                g.setColour (colours::creamDim);
                g.drawText (label, rowRect.withWidth (26), juce::Justification::centredLeft, false);

                g.setFont (monoFont (13.0f, true));
                g.setColour (colours::cream);
                const auto text = lufs <= -99.0f ? juce::String ("--.-")
                                                 : juce::String (lufs, 1);
                g.drawText (text + " LUFS", rowRect.withTrimmedLeft (26),
                            juce::Justification::centredLeft, false);
            };

            line ("M",   meters.lufsM, 0);
            line ("S",   meters.lufsS, 1);
            line ("INT", meters.lufsI, 2);

            // correlation bar
            const juce::Rectangle<int> corrRect (right.getX(), metersRect.getY() + 14 + 4 * 22 + 6,
                                                 right.getWidth() - 4, 12);
            g.setColour (colours::slot);
            g.fillRect (corrRect);
            g.setColour (colours::line);
            g.drawRect (corrRect, 1);

            const auto midX = (float) corrRect.getCentreX();
            const auto cw   = (float) corrRect.getWidth() * 0.5f * juce::jlimit (-1.0f, 1.0f, meters.correlation);
            g.setColour (meters.correlation >= 0.0f ? colours::cueTeal : colours::cueEmber);
            if (cw >= 0.0f)
                g.fillRect (midX, (float) corrRect.getY() + 1.5f, cw, (float) corrRect.getHeight() - 3.0f);
            else
                g.fillRect (midX + cw, (float) corrRect.getY() + 1.5f, -cw, (float) corrRect.getHeight() - 3.0f);

            g.setFont (monoFont (8.5f));
            g.setColour (colours::creamDim);
            g.drawText ("-1", corrRect.getX(), corrRect.getBottom() + 1, 18, 10, juce::Justification::left, false);
            g.drawText ("CORR", corrRect, juce::Justification::centredTop, false);
            g.drawText ("+1", corrRect.getRight() - 18, corrRect.getBottom() + 1, 18, 10, juce::Justification::right, false);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterPanel)
    };
}
