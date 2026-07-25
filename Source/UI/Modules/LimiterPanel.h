#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <array>
#include <cmath>
#include <functional>

namespace cue
{
    // Multiband (L3-style) limiter: GAIN / CEILING / RELEASE, AUTO (ARC) and
    // TP (true-peak) switches, plus a live per-band gain-reduction display.
    class LimiterPanel final : public ModulePanel,
                               private juce::Timer
    {
    public:
        explicit LimiterPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "LIMITER", pid::limOn, colours::cueRed)
        {
            setRackHardwareVisible (false);
            setDarkCardChrome (true);

            gain.setTooltip ("Drive into the multiband limiter");
            ceiling.setTooltip ("Maximum output ceiling");
            release.setTooltip ("Manual release time when AUTO is disabled");
            autoRel.setTooltip ("Program-dependent automatic release");
            truePeak.setTooltip ("True-peak inter-sample limiting");
            autoRel.getProperties().set ("cueToggleFontSize", 9.0);
            truePeak.getProperties().set ("cueToggleFontSize", 9.0);
        }

        // negative dB per band, from the processor
        void setBandGRSource (std::function<float (int)> src, int numBands)
        {
            bandGRSource = std::move (src);
            bands = juce::jlimit (1, (int) dispGr.size(), numBands);
            dispGr.fill (0.0f);
            peakGr.fill (0.0f);
            peakHold.fill (0);
            startTimerHz (30);
        }

    private:
        juce::Slider& gain    { addKnob (pid::limGain,    "GAIN", " DB") };
        juce::Slider& ceiling { addKnob (pid::limCeiling, "CEILING", " DB") };
        juce::Slider& release { addKnob (pid::limRelease, "RELEASE", " MS", 0) };
        juce::ToggleButton& autoRel  { addToggle (pid::limAutoRel,  "AUTO") };
        juce::ToggleButton& truePeak { addToggle (pid::limTruePeak, "TP") };

        juce::Rectangle<int> barsRect;
        std::function<float (int)> bandGRSource;
        std::array<float, 5> dispGr { {} };
        std::array<float, 5> peakGr { {} };
        std::array<int, 5> peakHold { {} };
        int bands = 4;
        bool compactLayout = false;

        static constexpr float maxGrDb = 12.0f;    // horizontal display range
        static constexpr int peakHoldFrames = 24; // 0.8 seconds at 30 Hz

        static juce::Colour primaryInk()   { return juce::Colour (0xfff4f7fb); }
        static juce::Colour secondaryInk() { return juce::Colour (0xff9aa7b8); }
        static juce::Colour meterWell()    { return juce::Colour (0xff05080d); }
        static juce::Colour meterLine()    { return juce::Colour (0xff334155); }

        void timerCallback() override
        {
            // Polling is message-thread only. Hidden/parked cards do not need
            // meter work; the next visible tick catches up from the live source.
            if (bandGRSource == nullptr || ! isShowing())
                return;

            bool changed = false;
            for (int b = 0; b < bands; ++b)
            {
                const auto reading = bandGRSource (b);
                const auto target = std::isfinite (reading)
                    ? juce::jlimit (0.0f, 48.0f, -reading)
                    : 0.0f;
                const auto next = juce::jmax (target, dispGr[(size_t) b] - 0.72f);
                if (! juce::approximatelyEqual (next, dispGr[(size_t) b]))
                {
                    dispGr[(size_t) b] = next;
                    changed = true;
                }

                auto nextPeak = peakGr[(size_t) b];
                if (target >= nextPeak)
                {
                    nextPeak = target;
                    peakHold[(size_t) b] = peakHoldFrames;
                }
                else if (peakHold[(size_t) b] > 0)
                {
                    --peakHold[(size_t) b];
                }
                else
                {
                    nextPeak = juce::jmax (target, nextPeak - 0.18f);
                }

                if (! juce::approximatelyEqual (nextPeak, peakGr[(size_t) b]))
                {
                    peakGr[(size_t) b] = nextPeak;
                    changed = true;
                }
            }
            if (changed && ! barsRect.isEmpty())
                repaint (barsRect.expanded (2));
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 100 || area.getHeight() < 72)
            {
                barsRect = {};
                gain.setBounds (juce::Rectangle<int>());
                ceiling.setBounds (juce::Rectangle<int>());
                release.setBounds (juce::Rectangle<int>());
                autoRel.setBounds (juce::Rectangle<int>());
                truePeak.setBounds (juce::Rectangle<int>());
                return;
            }

            compactLayout = area.getWidth() < 500;

            if (compactLayout)
            {
                // A ~435 px half card cannot afford a permanently reserved
                // 260 px meter. Stack a concise live display over the controls.
                auto toggleRow = area.removeFromTop (20);
                autoRel.setBounds (toggleRow.removeFromLeft (toggleRow.getWidth() / 2)
                                            .reduced (3, 0));
                truePeak.setBounds (toggleRow.reduced (3, 0));
                area.removeFromTop (juce::jmin (3, area.getHeight()));

                auto knobRow = area.removeFromBottom (juce::jmin (54, area.getHeight()));
                area.removeFromBottom (juce::jmin (4, area.getHeight()));
                barsRect = area;

                const auto cellW = juce::jmax (1, knobRow.getWidth() / 3);
                placeKnob (gain,    knobRow.removeFromLeft (cellW), 42);
                placeKnob (ceiling, knobRow.removeFromLeft (cellW), 42);
                placeKnob (release, knobRow, 42);
                return;
            }

            const auto meterWidth = juce::jlimit (200, 360,
                juce::roundToInt ((float) area.getWidth() * 0.44f));
            barsRect = area.removeFromRight (meterWidth);
            area.removeFromRight (juce::jmin (8, area.getWidth()));

            auto toggleRow = area.removeFromBottom (22);
            autoRel.setBounds  (toggleRow.removeFromLeft (toggleRow.getWidth() / 2).reduced (2, 0));
            truePeak.setBounds (toggleRow.reduced (2, 0));
            area.removeFromBottom (juce::jmin (3, area.getHeight()));

            const auto cellW = juce::jmax (1, area.getWidth() / 3);
            placeKnob (gain,    area.removeFromLeft (cellW), 58);
            placeKnob (ceiling, area.removeFromLeft (cellW), 58);
            placeKnob (release, area, 58);
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            const auto minMeterWidth = compactLayout ? 100 : 120;
            const auto minMeterHeight = compactLayout ? 48 : 54;
            if (barsRect.getWidth() < minMeterWidth || barsRect.getHeight() < minMeterHeight
                || bands <= 0)
                return;

            auto meter = barsRect.toFloat().reduced (compactLayout ? 2.5f : 3.5f,
                                                     compactLayout ? 2.0f : 3.0f);
            g.setColour (meterWell());
            g.fillRoundedRectangle (meter, 4.0f);
            g.setColour (colours::cueRed.withAlpha (0.72f));
            g.drawRoundedRectangle (meter, 4.0f, 1.0f);

            auto content = meter.toNearestInt().reduced (compactLayout ? 5 : 7,
                                                         compactLayout ? 3 : 4);
            auto header = content.removeFromTop (compactLayout ? 14 : 16);
            float maxDisplayed = 0.0f;
            for (int b = 0; b < bands; ++b)
                maxDisplayed = juce::jmax (maxDisplayed, dispGr[(size_t) b]);

            g.setFont (uiFont (compactLayout ? 7.6f : 8.5f, true));
            g.setColour (primaryInk().withAlpha (0.88f));
            g.drawText (compactLayout ? "GR" : "GAIN REDUCTION",
                        header.removeFromLeft (juce::jmax (compactLayout ? 28 : 80,
                                                          header.getWidth() / 2)),
                        juce::Justification::centredLeft, false);
            g.setColour (getAccent().withAlpha (0.94f));
            g.setFont (monoFont (compactLayout ? 7.2f : 8.1f, true));
            g.drawText (juce::String (maxDisplayed, 1) + (compactLayout ? " DB" : " DB MAX"), header,
                        juce::Justification::centredRight, false);

            const auto labelWidth = compactLayout ? 22 : 29;
            if (! compactLayout)
            {
                auto ruler = content.removeFromTop (11);
                auto rulerTrack = ruler.withTrimmedLeft (labelWidth + 4).withTrimmedRight (3);
                g.setFont (monoFont (6.4f));
                g.setColour (secondaryInk().withAlpha (0.72f));
                for (int division = 0; division <= 4; ++division)
                {
                    const auto x = rulerTrack.getX()
                        + juce::roundToInt ((float) rulerTrack.getWidth() * (float) division / 4.0f);
                    const auto value = division * 3;
                    g.drawText (juce::String (value), x - 10, ruler.getY(), 20, ruler.getHeight(),
                                juce::Justification::centred, false);
                }
            }

            static const char* names[] { "LO", "LM", "HM", "HI", "AIR" };
            const auto rowHeight = (float) content.getHeight() / (float) bands;
            for (int b = 0; b < bands; ++b)
            {
                juce::Rectangle<float> row ((float) content.getX(),
                                             (float) content.getY() + rowHeight * (float) b,
                                             (float) content.getWidth(), rowHeight);
                g.setColour (secondaryInk());
                g.setFont (uiFont (compactLayout ? 6.5f : 7.0f, true));
                g.drawText (names[juce::jmin (b, 4)],
                            juce::roundToInt (row.getX()), juce::roundToInt (row.getY()),
                            labelWidth, juce::roundToInt (row.getHeight()),
                            juce::Justification::centred, false);

                auto track = row.withTrimmedLeft ((float) labelWidth + 4.0f)
                                .withTrimmedRight (3.0f)
                                .reduced (0.0f, juce::jmax (1.0f,
                                                          rowHeight * (compactLayout ? 0.12f : 0.18f)));
                g.setColour (juce::Colours::black.withAlpha (0.48f));
                g.fillRoundedRectangle (track, 2.0f);

                for (int division = 1; division < 4; ++division)
                {
                    const auto x = track.getX() + track.getWidth() * (float) division / 4.0f;
                    g.setColour (secondaryInk().withAlpha (0.15f));
                    g.drawVerticalLine (juce::roundToInt (x), track.getY() + 1.0f,
                                        track.getBottom() - 1.0f);
                }

                const auto fraction = juce::jlimit (0.0f, 1.0f,
                    dispGr[(size_t) b] / maxGrDb);
                if (fraction > 0.001f)
                {
                    auto fill = track.withWidth (juce::jmax (2.0f, track.getWidth() * fraction));
                    g.setColour (colours::cueRed.withAlpha (0.96f));
                    g.fillRoundedRectangle (fill, 2.0f);

                    g.setColour (colours::cueWhite.withAlpha (0.68f));
                    g.drawVerticalLine (juce::roundToInt (fill.getRight()),
                                        fill.getY() + 1.0f, fill.getBottom() - 1.0f);
                }

                const auto peakFraction = juce::jlimit (0.0f, 1.0f,
                    peakGr[(size_t) b] / maxGrDb);
                if (peakFraction > 0.005f)
                {
                    const auto peakX = track.getX() + track.getWidth() * peakFraction;
                    g.setColour (colours::cueWhite.withAlpha (0.82f));
                    g.drawVerticalLine (juce::roundToInt (peakX), track.getY(), track.getBottom());
                }

                g.setColour (meterLine().withAlpha (0.88f));
                g.drawRoundedRectangle (track, 2.0f, 0.8f);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LimiterPanel)
    };
}
