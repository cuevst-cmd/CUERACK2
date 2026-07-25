#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include "DSP/MeterProbe.h"

namespace cue
{
    // ========================================================================
    // Master: IN/OUT trims + the mastering meter suite:
    //   - horizontal peak L/R bars with peak-hold (dB scale, hot zone above -3)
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
            setRackHardwareVisible (false);
            setDarkCardChrome (true);

            addAndMakeVisible (resetButton);
            resetButton.setButtonText ("RST");
            resetButton.setTooltip ("Reset integrated loudness");
            resetButton.setColour (juce::TextButton::buttonColourId,
                                   juce::Colour (0xff111721));
            resetButton.setColour (juce::TextButton::textColourOffId,
                                   juce::Colour (0xffa8b4c4));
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
        juce::Rectangle<int> metersRect, peakMetersRect, loudnessRect, correlationRect;

        static juce::Colour primaryInk()   { return juce::Colour (0xfff4f7fb); }
        static juce::Colour secondaryInk() { return juce::Colour (0xff9aa7b8); }
        static juce::Colour meterWell()    { return juce::Colour (0xff05080d); }
        static juce::Colour meterLine()    { return juce::Colour (0xff334155); }

        void timerCallback() override
        {
            // Meter polling is message-thread work. Do not wake an offscreen
            // terminal card; the source remains live and is sampled on return.
            if (meterSource == nullptr || ! isShowing())
                return;

            meters = meterSource();

            // bar ballistics: instant rise, smooth fall; peak-hold decays slowly
            barL = juce::jmax (meters.peakL, barL * 0.82f);
            barR = juce::jmax (meters.peakR, barR * 0.82f);
            holdL = juce::jmax (meters.peakL, holdL * 0.994f);
            holdR = juce::jmax (meters.peakR, holdR * 0.994f);

            if (! metersRect.isEmpty())
                repaint (metersRect.expanded (2));
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.getWidth() < 320 || area.getHeight() < 80)
            {
                inTrim.setBounds (juce::Rectangle<int>());
                outTrim.setBounds (juce::Rectangle<int>());
                resetButton.setBounds (juce::Rectangle<int>());
                metersRect = {};
                peakMetersRect = {};
                loudnessRect = {};
                correlationRect = {};
                return;
            }

            // MASTER is a wide terminal card. Keep its instrumentation grouped
            // on ultrawide hosts instead of stretching meters across the window.
            auto deck = area;
            if (deck.getWidth() > 1240)
                deck = deck.withSizeKeepingCentre (1240, deck.getHeight());

            auto knobs = deck.removeFromLeft (
                juce::jlimit (180, 220, deck.getWidth() / 4));
            const int c2 = knobs.getWidth() / 2;
            placeKnob (inTrim,  knobs.removeFromLeft (c2), 50);
            placeKnob (outTrim, knobs, 50);

            deck.removeFromLeft (juce::jmin (10, deck.getWidth()));
            metersRect = deck;

            auto meterLayout = metersRect.reduced (2, 4);
            const auto telemetryWidth = juce::jmin (
                meterLayout.getWidth(),
                juce::jlimit (180, 330, meterLayout.getWidth() * 2 / 5));
            auto telemetry = meterLayout.removeFromRight (telemetryWidth);
            meterLayout.removeFromRight (juce::jmin (10, meterLayout.getWidth()));
            peakMetersRect = meterLayout;

            correlationRect = telemetry.removeFromBottom (
                juce::jmin (36, juce::jmax (0, telemetry.getHeight() / 3)));
            telemetry.removeFromBottom (juce::jmin (5, telemetry.getHeight()));
            loudnessRect = telemetry;

            // RST stays on the integrated-loudness row.
            constexpr int headerH = 16;
            const auto rowH = juce::jmax (1, (loudnessRect.getHeight() - headerH) / 3);
            juce::Rectangle<int> integratedRow (
                loudnessRect.getX(), loudnessRect.getY() + headerH + rowH * 2,
                loudnessRect.getWidth(), rowH);
            resetButton.setBounds (integratedRow.removeFromRight (34)
                                                .withSizeKeepingCentre (32, 16));
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (metersRect.getWidth() < 120 || metersRect.getHeight() < 64)
                return;

            drawPeakMeters (g);
            drawLoudness (g);
            drawCorrelation (g);
        }

        void drawPeakMeters (juce::Graphics& g) const
        {
            if (peakMetersRect.getWidth() < 120 || peakMetersRect.getHeight() < 54)
                return;

            const auto frame = peakMetersRect.toFloat();
            g.setColour (meterWell().withAlpha (0.92f));
            g.fillRoundedRectangle (frame, 4.0f);
            g.setColour (meterLine().interpolatedWith (colours::cueGreen, 0.18f));
            g.drawRoundedRectangle (frame, 4.0f, 1.0f);

            auto inner = peakMetersRect.reduced (7, 5);
            auto heading = inner.removeFromTop (15);
            g.setFont (uiFont (9.0f, true));
            g.setColour (secondaryInk());
            g.drawText ("STEREO PEAK  /  DBFS", heading,
                        juce::Justification::centredLeft, false);

            auto scale = inner.removeFromBottom (19);
            inner.removeFromBottom (2);
            constexpr int rowGap = 5;
            const auto rowH = juce::jmax (1, (inner.getHeight() - rowGap) / 2);
            auto leftRow = inner.removeFromTop (rowH);
            inner.removeFromTop (juce::jmin (rowGap, inner.getHeight()));
            auto rightRow = inner;

            constexpr int labelW = 18;
            constexpr int valueW = 48;
            const auto dbToX = [] (juce::Rectangle<int> track, float db)
            {
                const auto amount = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                return (float) track.getX() + amount * (float) track.getWidth();
            };

            const auto drawChannel = [&] (juce::Rectangle<int> row, const char* name,
                                          float level, float held)
            {
                auto label = row.removeFromLeft (labelW);
                auto value = row.removeFromRight (valueW);
                auto track = row.reduced (2, 5);

                g.setFont (uiFont (10.0f, true));
                g.setColour (primaryInk());
                g.drawText (name, label, juce::Justification::centred, false);

                g.setColour (meterWell().withAlpha (0.96f));
                g.fillRoundedRectangle (track.toFloat(), 2.0f);

                static constexpr float gridDb[] { -48.0f, -36.0f, -24.0f, -12.0f, -6.0f, -3.0f };
                for (const auto db : gridDb)
                {
                    const auto x = dbToX (track, db);
                    g.setColour ((db >= -3.0f ? colours::cueRed : secondaryInk())
                                     .withAlpha (db >= -3.0f ? 0.38f : 0.15f));
                    g.drawVerticalLine (juce::roundToInt (x),
                                        (float) track.getY() + 1.0f,
                                        (float) track.getBottom() - 1.0f);
                }

                const auto db = juce::Decibels::gainToDecibels (level, -60.0f);
                const auto endX = dbToX (track, db);
                const auto warningX = dbToX (track, -12.0f);
                const auto hotX = dbToX (track, -3.0f);
                const auto top = (float) track.getY() + 2.0f;
                const auto height = juce::jmax (0.0f, (float) track.getHeight() - 4.0f);

                const auto fillBand = [&] (float start, float end, juce::Colour colour)
                {
                    if (end > start && height > 0.0f)
                    {
                        g.setColour (colour);
                        g.fillRect (start, top, end - start, height);
                    }
                };

                const auto startX = (float) track.getX() + 1.0f;
                fillBand (startX, juce::jmin (endX, warningX),
                          colours::cueGreen.withAlpha (0.86f));
                fillBand (juce::jmax (startX, warningX), juce::jmin (endX, hotX),
                          primaryInk().withAlpha (0.90f));
                fillBand (juce::jmax (startX, hotX), endX,
                          colours::cueRed.withAlpha (0.96f));

                const auto holdDb = juce::Decibels::gainToDecibels (held, -60.0f);
                if (held > 0.000001f)
                {
                    const auto holdX = dbToX (track, holdDb);
                    g.setColour (holdDb > -1.0f ? colours::cueRed : primaryInk());
                    g.fillRect (holdX - 1.0f, (float) track.getY() - 1.0f,
                                2.0f, (float) track.getHeight() + 2.0f);
                }

                g.setColour (meterLine());
                g.drawRoundedRectangle (track.toFloat(), 2.0f, 1.0f);

                g.setFont (monoFont (9.0f, true));
                g.setColour (db > -3.0f ? colours::cueRed : primaryInk());
                const auto valueText = db <= -59.9f ? juce::String ("-INF")
                                                    : juce::String (db, db > -10.0f ? 1 : 0);
                g.drawText (valueText, value, juce::Justification::centredRight, false);
            };

            drawChannel (leftRow,  "L", barL, holdL);
            drawChannel (rightRow, "R", barR, holdR);

            auto scaleTrack = scale;
            scaleTrack.removeFromLeft (labelW);
            scaleTrack.removeFromRight (valueW);
            scaleTrack = scaleTrack.reduced (2, 0);
            g.setFont (monoFont (7.5f));
            g.setColour (secondaryInk().withAlpha (0.86f));
            for (const auto db : { -60.0f, -36.0f, -18.0f, -6.0f, 0.0f })
            {
                const auto x = dbToX (scaleTrack, db);
                g.drawText (juce::String ((int) db), juce::roundToInt (x) - 13,
                            scale.getY(), 26, scale.getHeight(),
                            juce::Justification::centredTop, false);
            }
        }

        void drawLoudness (juce::Graphics& g) const
        {
            if (loudnessRect.getWidth() < 100 || loudnessRect.getHeight() < 48)
                return;

            const auto frame = loudnessRect.toFloat();
            g.setColour (meterWell().withAlpha (0.88f));
            g.fillRoundedRectangle (frame, 4.0f);
            g.setColour (meterLine().interpolatedWith (colours::cueYellow, 0.15f));
            g.drawRoundedRectangle (frame, 4.0f, 1.0f);

            constexpr int headerH = 16;
            const auto rowH = juce::jmax (1, (loudnessRect.getHeight() - headerH) / 3);
            g.setFont (uiFont (8.8f, true));
            g.setColour (secondaryInk());
            g.drawText ("LOUDNESS  /  BS.1770", loudnessRect.withHeight (headerH).reduced (7, 0),
                        juce::Justification::centredLeft, false);

            const auto drawLine = [&] (const char* name, float lufs, int row)
            {
                juce::Rectangle<int> rowRect (
                    loudnessRect.getX() + 6,
                    loudnessRect.getY() + headerH + row * rowH,
                    juce::jmax (0, loudnessRect.getWidth() - 12), rowH);

                g.setFont (uiFont (9.0f, true));
                g.setColour (secondaryInk());
                g.drawText (name, rowRect.removeFromLeft (34),
                            juce::Justification::centredLeft, false);

                if (row == 2)
                    rowRect.removeFromRight (36); // reset button occupies this bay

                const auto text = lufs <= -99.0f ? juce::String ("--.-")
                                                 : juce::String (lufs, 1);
                g.setFont (monoFont (13.0f, true));
                g.setColour (lufs > -9.0f ? colours::cueRed : primaryInk());
                g.drawText (text, rowRect.removeFromLeft (juce::jmax (50, rowRect.getWidth() - 42)),
                            juce::Justification::centredRight, false);
                g.setFont (uiFont (8.0f, true));
                g.setColour (secondaryInk());
                g.drawText ("LUFS", rowRect, juce::Justification::centredLeft, false);

                if (row < 2)
                {
                    g.setColour (meterLine().withAlpha (0.42f));
                    g.drawHorizontalLine (rowRect.getBottom() - 1,
                                          (float) loudnessRect.getX() + 7.0f,
                                          (float) loudnessRect.getRight() - 7.0f);
                }
            };

            drawLine ("M",   meters.lufsM, 0);
            drawLine ("S",   meters.lufsS, 1);
            drawLine ("INT", meters.lufsI, 2);
        }

        void drawCorrelation (juce::Graphics& g) const
        {
            if (correlationRect.getWidth() < 100 || correlationRect.getHeight() < 20)
                return;

            const auto frame = correlationRect.toFloat();
            g.setColour (meterWell().withAlpha (0.88f));
            g.fillRoundedRectangle (frame, 4.0f);
            g.setColour (meterLine().interpolatedWith (colours::cueGreen, 0.15f));
            g.drawRoundedRectangle (frame, 4.0f, 1.0f);

            auto row = correlationRect.reduced (6, 7);
            auto label = row.removeFromLeft (34);
            auto value = row.removeFromRight (40);
            auto bar = row.reduced (2, 2);

            g.setFont (uiFont (8.0f, true));
            g.setColour (secondaryInk());
            g.drawText ("CORR", label, juce::Justification::centredLeft, false);

            g.setColour (meterWell().withAlpha (0.96f));
            g.fillRoundedRectangle (bar.toFloat(), 2.0f);
            const auto middle = (float) bar.getCentreX();
            const auto amount = juce::jlimit (-1.0f, 1.0f, meters.correlation);
            const auto width = (float) bar.getWidth() * 0.5f * amount;
            g.setColour (amount >= 0.0f ? colours::cueGreen : colours::cueRed);
            if (width >= 0.0f)
                g.fillRect (middle, (float) bar.getY() + 1.0f,
                            width, (float) bar.getHeight() - 2.0f);
            else
                g.fillRect (middle + width, (float) bar.getY() + 1.0f,
                            -width, (float) bar.getHeight() - 2.0f);
            g.setColour (secondaryInk().withAlpha (0.50f));
            g.drawVerticalLine (juce::roundToInt (middle),
                                (float) bar.getY(), (float) bar.getBottom());
            g.setColour (meterLine());
            g.drawRoundedRectangle (bar.toFloat(), 2.0f, 1.0f);

            g.setFont (monoFont (8.5f, true));
            g.setColour (amount < 0.0f ? colours::cueRed : primaryInk());
            g.drawText (juce::String (amount >= 0.0f ? "+" : "") + juce::String (amount, 2), value,
                        juce::Justification::centredRight, false);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterPanel)
    };
}
