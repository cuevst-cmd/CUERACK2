#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include "DSP/MeterProbe.h"

namespace cue
{
    // ========================================================================
    // Master: IN/OUT trims + the mastering meter suite:
    //   - peak L/R bars with peak-hold and a dBFS scale, plus the held value
    //     printed under each bar
    //   - LUFS momentary / short-term / integrated (BS.1770) and max true
    //     peak in dBTP. RST clears integrated and the true-peak hold; M and S
    //     keep running.
    //   - delivery ruler: integrated against the Apple Music (-16 LUFS) and
    //     Spotify (-14 LUFS) normalisation targets, with the offset each
    //     platform would apply spelled out beneath
    //   - stereo correlation bar (-1 .. +1)
    //
    // The panel holds a pinned slot in the bottom-right of the rack, so it has
    // a known, generous width instead of whatever a weighted reflow left over.
    // Everything is laid out from a single top-down stack in layoutContent()
    // and merely drawn in paintContent(); type sizes scale with the block they
    // land in, and the optional blocks (delivery ruler, then correlation) drop
    // out cleanly if the window is squeezed short.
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
            resetButton.setTooltip ("Reset integrated loudness and the max true-peak hold");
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
        // Streaming loudness normalisation targets. Both platforms specify a
        // -1 dBTP ceiling: lossy codecs reconstruct inter-sample peaks above
        // the sample peaks they were encoded from, so a master sitting at
        // 0 dBFS clips on decode even though the file itself never does.
        static constexpr float kAppleTargetLufs     = -16.0f;   // Apple Music / Sound Check
        static constexpr float kSpotifyTargetLufs   = -14.0f;   // Spotify, "Normal" playback
        static constexpr float kTruePeakCeilingDbtp = -1.0f;
        static constexpr float kTargetToleranceLu   = 0.5f;

        // Ruler span, tight enough around the two targets to stay readable.
        static constexpr float kRulerMinLufs = -20.0f;
        static constexpr float kRulerMaxLufs = -10.0f;

        // Meter floor for the peak bars.
        static constexpr float kBarFloorDb = -60.0f;

        // Block heights. The meter block takes whatever is left over, so it is
        // the one that grows with the window.
        static constexpr int kTrimsH       = 74;
        static constexpr int kCorrH        = 32;
        static constexpr int kDeliveryH    = 40;
        static constexpr int kBlockGap     = 8;
        static constexpr int kMinMetersH   = 92;
        static constexpr int kMeterHeadH   = 15;
        static constexpr int kBarCaptionH  = 16;

        juce::Slider& inTrim  { addKnob (pid::masterIn,  "IN", " DB") };
        juce::Slider& outTrim { addKnob (pid::masterOut, "OUT", " DB") };
        juce::TextButton resetButton;

        std::function<dsp::MasterMeters()> meterSource;
        std::function<void()> onResetIntegrated;

        dsp::MasterMeters meters;
        float holdL = 0.0f, holdR = 0.0f, barL = 0.0f, barR = 0.0f;

        // Laid out once per resize, drawn every meter tick.
        juce::Rectangle<int> liveArea, headerRect, barsRect, scaleRect,
                             barCaptionRect, readoutRect, deliveryRect, corrRect;
        int readoutPitch = 24, readoutTop = 0;
        float labelFont = 10.0f, valueFont = 17.0f;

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

            repaint (liveArea);
        }

        //======================================================================
        void layoutContent (juce::Rectangle<int> area) override
        {
            headerRect = barsRect = scaleRect = barCaptionRect = {};
            readoutRect = deliveryRect = corrRect = {};

            // ---- trims row, anchored to the bottom -----------------------
            const int trimsH = juce::jlimit (56, kTrimsH, area.getHeight() / 3);
            layoutTrims (area.removeFromBottom (trimsH));
            area.removeFromBottom (kBlockGap);

            // Everything above the trims is meter, and every bit of it is
            // repainted on the 20 Hz tick.
            liveArea = area;

            // ---- optional blocks, dropped shortest-first when squeezed ----
            if (area.getHeight() >= kMinMetersH + kCorrH + kBlockGap)
            {
                corrRect = area.removeFromBottom (kCorrH);
                area.removeFromBottom (kBlockGap);
            }

            if (area.getHeight() >= kMinMetersH + kDeliveryH + kBlockGap)
            {
                deliveryRect = area.removeFromBottom (kDeliveryH);
                area.removeFromBottom (kBlockGap);
            }

            // ---- meter block: bars + scale on the left, readouts right ----
            // Below this there is no honest way to draw a bar and four rows;
            // leaving the rects empty makes paintContent bail rather than
            // drawing a two-pixel meter.
            auto meterBlock = area;
            if (meterBlock.getHeight() < 44 || meterBlock.getWidth() < 60)
                return;

            if (meterBlock.getHeight() >= 112)
                headerRect = meterBlock.removeFromTop (kMeterHeadH);

            // 45%, not 35%: the bars are what gets watched, and the readouts
            // only need room for a label, five digits and a unit.
            const int barsW = juce::jlimit (86, 190,
                                            juce::roundToInt ((float) meterBlock.getWidth() * 0.45f));
            barsRect = meterBlock.removeFromLeft (barsW);
            meterBlock.removeFromLeft (kBlockGap);
            readoutRect = meterBlock;

            if (barsRect.getHeight() >= 76)
                barCaptionRect = barsRect.removeFromBottom (kBarCaptionH);
            scaleRect = barsRect.removeFromRight (juce::jlimit (20, 32, barsW / 4));

            // Rows are spread over the whole column and centred in it. Pinning
            // them to a fixed pitch left the bottom third of a tall panel empty
            // while the bars beside them ran full height - and, at the editor's
            // minimum size, pushed the fourth row out of its own well and into
            // the trim knobs. The pitch therefore has no floor that the column
            // cannot honour.
            readoutPitch = juce::jlimit (11, 46, readoutRect.getHeight() / 4);
            readoutTop = readoutRect.getY()
                           + juce::jmax (0, (readoutRect.getHeight() - readoutPitch * 4) / 2);
            labelFont = juce::jlimit (7.0f, 13.0f, (float) readoutPitch * 0.40f);
            valueFont = juce::jlimit (9.0f, 23.0f, (float) readoutPitch * 0.62f);
        }

        void layoutTrims (juce::Rectangle<int> trims)
        {
            const int buttonW = juce::jlimit (40, 56, trims.getWidth() / 5);
            auto buttonCell = trims.removeFromRight (buttonW);
            resetButton.setBounds (buttonCell.withSizeKeepingCentre (
                                       buttonW, juce::jlimit (22, 30, trims.getHeight() / 2)));

            const int knobSize = juce::jlimit (34, 56, trims.getHeight() - 18);
            const int half = trims.getWidth() / 2;
            placeKnob (inTrim,  trims.removeFromLeft (half), knobSize);
            placeKnob (outTrim, trims, knobSize);
        }

        //======================================================================
        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (readoutRect.isEmpty())
                return;

            if (! headerRect.isEmpty())
            {
                g.setFont (monoFont (9.0f));
                g.setColour (colours::creamDim.withAlpha (0.8f));
                g.drawText ("PEAK  dBFS", headerRect.withWidth (barsRect.getWidth() + scaleRect.getWidth()),
                            juce::Justification::centredLeft, false);
                g.drawText ("LOUDNESS", headerRect.withLeft (readoutRect.getX()),
                            juce::Justification::centredLeft, false);
            }

            drawPeakBars (g);
            drawReadouts (g);

            if (! deliveryRect.isEmpty())
                drawDelivery (g, deliveryRect);

            if (! corrRect.isEmpty())
                drawCorrelation (g, corrRect);
        }

        //======================================================================
        void drawPeakBars (juce::Graphics& g) const
        {
            auto bars = barsRect;

            const auto dbToY = [&] (float db)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f, (db - kBarFloorDb) / -kBarFloorDb);
                return (float) bars.getBottom() - frac * (float) bars.getHeight();
            };

            const auto barW = juce::jmax (6, (bars.getWidth() - 6) / 2);
            auto zoneL = bars.removeFromLeft (barW);
            bars.removeFromLeft (juce::jmin (6, juce::jmax (0, bars.getWidth() - barW)));
            auto zoneR = bars.removeFromLeft (barW);

            const auto drawBar = [&] (juce::Rectangle<int> zone, float lin, float hold,
                                      const juce::String& channel)
            {
                g.setColour (colours::slot);
                g.fillRect (zone);

                const auto db   = juce::Decibels::gainToDecibels (lin, kBarFloorDb);
                const auto fill = zone.toFloat().withTop (dbToY (db));
                const auto hotY = dbToY (-3.0f);

                // Body below -3 in cream, the hot zone above it in ember.
                g.setColour (colours::cream.withAlpha (0.85f));
                g.fillRect (fill.withTop (juce::jmax (fill.getY(), hotY)));

                if (fill.getY() < hotY)
                {
                    g.setColour (colours::cueEmber);
                    g.fillRect (fill.withBottom (hotY));
                }

                // The -3 line, so the hot zone reads as a marked region rather
                // than a colour that appears from nowhere.
                g.setColour (colours::line.withAlpha (0.8f));
                g.drawLine ((float) zone.getX(), hotY, (float) zone.getRight(), hotY, 1.0f);

                const auto holdDb = juce::Decibels::gainToDecibels (hold, kBarFloorDb);
                g.setColour (holdDb > -1.0f ? colours::cueEmber : colours::cream);
                g.fillRect ((float) zone.getX(), dbToY (holdDb) - 1.5f,
                            (float) zone.getWidth(), 3.0f);

                g.setColour (colours::line);
                g.drawRect (zone, 1);

                if (zone.getWidth() >= 18)
                {
                    g.setFont (monoFont (juce::jlimit (8.0f, 11.0f, (float) zone.getWidth() * 0.32f), true));
                    g.setColour (colours::creamDim.withAlpha (0.85f));
                    g.drawText (channel, zone.withHeight (14).translated (0, 2),
                                juce::Justification::centred, false);
                }
            };

            drawBar (zoneL, barL, holdL, "L");
            drawBar (zoneR, barR, holdR, "R");

            // Scale, labelled every 6 dB near the top where the decisions are
            // made and sparser below where it is only orientation.
            if (scaleRect.getWidth() >= 16)
            {
                const auto scaleFont = juce::jlimit (8.0f, 10.5f, (float) scaleRect.getWidth() * 0.40f);
                const auto labelH = scaleFont + 2.0f;

                // Bounds built with jmax so they can never invert: on a bar
                // shorter than one label, `bottom - labelH` lands above `top`
                // and jlimit asserts once per scale mark, every repaint.
                const auto topLimit = (float) barsRect.getY();
                const auto bottomLimit = juce::jmax (topLimit, (float) barsRect.getBottom() - labelH);

                // Ticks are always drawn; a label is only drawn if it clears
                // the one above it. On a short bar 0 and -3 are five pixels
                // apart and printed on top of each other otherwise.
                auto lastLabelY = -1000.0f;

                for (auto db : { 0.0f, -3.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f })
                {
                    const auto marked = juce::approximatelyEqual (db, -3.0f);
                    const auto lineY = dbToY (db);

                    g.setColour (marked ? colours::cueEmber.withAlpha (0.7f) : colours::line);
                    g.drawLine ((float) scaleRect.getX() - 2.0f, lineY,
                                (float) scaleRect.getX() + 2.0f, lineY, 1.0f);

                    const auto textY = juce::jlimit (topLimit, bottomLimit, lineY - labelH * 0.5f);
                    if (textY - lastLabelY < labelH)
                        continue;
                    lastLabelY = textY;

                    g.setFont (monoFont (scaleFont));
                    g.setColour (marked ? colours::cueEmber.withAlpha (0.85f) : colours::creamDim);
                    g.drawText (juce::String ((int) db), (float) scaleRect.getX() + 4.0f, textY,
                                (float) scaleRect.getWidth() - 4.0f, labelH,
                                juce::Justification::centredLeft, false);
                }
            }

            // Held value under each bar: the number a mastering pass actually
            // writes down, rather than one read off a bar by eye.
            if (! barCaptionRect.isEmpty())
            {
                const auto heldText = [] (float lin)
                {
                    const auto db = juce::Decibels::gainToDecibels (lin, kBarFloorDb);
                    return db <= kBarFloorDb ? juce::String ("--.-") : juce::String (db, 1);
                };

                g.setFont (monoFont (juce::jlimit (8.0f, 11.0f, (float) barW * 0.26f), true));
                g.setColour (holdL > 1.0f ? colours::cueEmber : colours::creamDim);
                g.drawText (heldText (holdL), zoneL.getX() - 3, barCaptionRect.getY(),
                            barW + 6, barCaptionRect.getHeight(), juce::Justification::centred, false);
                g.setColour (holdR > 1.0f ? colours::cueEmber : colours::creamDim);
                g.drawText (heldText (holdR), zoneR.getX() - 3, barCaptionRect.getY(),
                            barW + 6, barCaptionRect.getHeight(), juce::Justification::centred, false);
            }
        }

        //======================================================================
        void drawReadouts (juce::Graphics& g) const
        {
            const auto value1dp = [] (float v)
            {
                return v <= -99.0f ? juce::String ("--.-") : juce::String (v, 1);
            };

            // Integrated decides how a platform renormalises the release, so it
            // carries the delivery verdict.
            const auto integratedColour = [&] (float v)
            {
                if (v <= -99.0f)
                    return colours::creamDim;
                if (v > kSpotifyTargetLufs + kTargetToleranceLu)
                    return colours::cueEmber;      // above both targets, both turn it down
                if (v < kAppleTargetLufs - kTargetToleranceLu)
                    return colours::creamDim;      // below both targets
                return colours::cueTeal;           // inside the delivery window
            };

            const auto tp = meters.truePeakMaxDbtp;
            const auto tpColour = tp <= -99.0f                     ? colours::creamDim
                                : tp > kTruePeakCeilingDbtp        ? colours::cueEmber   // over ceiling
                                : tp > kTruePeakCeilingDbtp - 1.0f ? colours::cueSand    // close to it
                                                                   : colours::cream;

            // A recessed well behind the numbers: it reads as one instrument
            // display rather than four captions floating on the plate.
            const juce::Rectangle<int> well (readoutRect.getX(), readoutTop,
                                             readoutRect.getWidth(), readoutPitch * 4);
            g.setColour (colours::slot);
            g.fillRoundedRectangle (well.toFloat(), 2.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (well.toFloat().reduced (0.5f), 2.0f, 1.0f);

            const int labelW = juce::jlimit (24, 44, well.getWidth() / 5);
            const int unitW  = well.getWidth() >= 132
                                 ? juce::jlimit (26, 42, well.getWidth() / 5) : 0;

            const auto row = [&] (int index, const juce::String& label, const juce::String& value,
                                  const juce::String& unit, juce::Colour valueColour)
            {
                auto cell = well.withY (well.getY() + index * readoutPitch)
                                .withHeight (readoutPitch)
                                .reduced (6, 0);

                g.setFont (monoFont (labelFont));
                g.setColour (colours::creamDim);
                g.drawText (label, cell.withWidth (labelW),
                            juce::Justification::centredLeft, false);

                if (unitW > 0)
                {
                    g.setFont (monoFont (labelFont * 0.88f));
                    g.setColour (colours::creamDim.withAlpha (0.7f));
                    g.drawText (unit, cell.removeFromRight (unitW),
                                juce::Justification::centredRight, false);
                }

                g.setFont (monoFont (valueFont, true));
                g.setColour (valueColour);
                g.drawText (value, cell.withTrimmedLeft (labelW),
                            juce::Justification::centredRight, false);

                if (index > 0)
                {
                    g.setColour (colours::line.withAlpha (index == 2 ? 0.85f : 0.35f));
                    g.drawLine ((float) well.getX() + 4.0f, (float) cell.getY(),
                                (float) well.getRight() - 4.0f, (float) cell.getY(), 1.0f);
                }
            };

            // M and S are "what it is doing now"; INT and TP are "what ships",
            // which is why the divider between them is the strong one.
            row (0, "M",   value1dp (meters.lufsM), "LUFS", colours::cream);
            row (1, "S",   value1dp (meters.lufsS), "LUFS", colours::cream);
            row (2, "INT", value1dp (meters.lufsI), "LUFS", integratedColour (meters.lufsI));
            row (3, "TP",  value1dp (tp),           "dBTP", tpColour);
        }

        //======================================================================
        // Horizontal -20..-10 LUFS scale carrying both platform targets and a
        // marker for the current integrated reading, so the delivery decision
        // is a glance rather than arithmetic.
        void drawDelivery (juce::Graphics& g, juce::Rectangle<int> block) const
        {
            // Same caption column as the correlation meter below it, so the two
            // read as one instrument stack rather than two stray widgets.
            auto caption = block.removeFromLeft (captionWidth (deliveryRect.getWidth()));
            auto legendRow = block.removeFromBottom (15);
            auto rulerRow = block;
            auto rect = rulerRow.removeFromBottom (juce::jmin (11, rulerRow.getHeight()));

            g.setFont (monoFont (9.0f));
            g.setColour (colours::creamDim);
            g.drawText ("DELIV", caption.withHeight (rect.getBottom() - caption.getY())
                                        .withY (caption.getY()),
                        juce::Justification::centredLeft, false);

            const auto lufsToX = [&] (float lufs)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f,
                                                (lufs - kRulerMinLufs) / (kRulerMaxLufs - kRulerMinLufs));
                return (float) rect.getX() + frac * (float) rect.getWidth();
            };

            g.setColour (colours::slot);
            g.fillRect (rect);

            // Band between the two targets: land in here and neither platform
            // shifts the release by more than 2 LU.
            const auto appleX   = lufsToX (kAppleTargetLufs);
            const auto spotifyX = lufsToX (kSpotifyTargetLufs);
            g.setColour (colours::cueTeal.withAlpha (0.22f));
            g.fillRect (appleX, (float) rect.getY(), spotifyX - appleX, (float) rect.getHeight());

            g.setColour (colours::line);
            g.drawRect (rect, 1);

            const auto tick = [&] (float lufs, juce::Colour c)
            {
                const auto x = lufsToX (lufs);
                g.setColour (c);
                g.fillRect (x - 1.0f, (float) rect.getY() - 2.0f, 2.0f, (float) rect.getHeight() + 4.0f);
            };

            tick (kAppleTargetLufs,   colours::cueSky);
            tick (kSpotifyTargetLufs, colours::cueTeal);

            // Range ends, so the ruler is a scale rather than an unlabelled bar.
            g.setFont (monoFont (7.5f));
            g.setColour (colours::creamDim.withAlpha (0.6f));
            g.drawText (juce::String ((int) kRulerMinLufs), rect.getX() + 2, rect.getY(),
                        22, rect.getHeight(), juce::Justification::centredLeft, false);
            g.drawText (juce::String ((int) kRulerMaxLufs), rect.getRight() - 24, rect.getY(),
                        22, rect.getHeight(), juce::Justification::centredRight, false);

            if (meters.lufsI > -99.0f)
            {
                const auto x = lufsToX (meters.lufsI);
                juce::Path marker;
                marker.addTriangle (x, (float) rect.getY() - 1.0f,
                                    x - 5.0f, (float) rect.getY() - 8.0f,
                                    x + 5.0f, (float) rect.getY() - 8.0f);
                g.setColour (colours::cueWhite);
                g.fillPath (marker);
            }

            // Both offsets share one row now that the panel is wide enough.
            const auto half = legendRow.getWidth() / 2;
            drawTargetLegend (g, "APPLE",   kAppleTargetLufs,   colours::cueSky,
                              legendRow.removeFromLeft (half).withTrimmedRight (6));
            drawTargetLegend (g, "SPOTIFY", kSpotifyTargetLufs, colours::cueTeal, legendRow);
        }

        // "APPLE  +2.6" — the offset the platform applies to the current
        // integrated reading. Positive means it gets turned down by that much.
        void drawTargetLegend (juce::Graphics& g, const juce::String& name, float targetLufs,
                               juce::Colour swatch, juce::Rectangle<int> cell) const
        {
            g.setColour (swatch);
            g.fillRect (cell.getX(), cell.getCentreY() - 3, 4, 6);

            g.setFont (monoFont (9.0f));
            g.setColour (colours::creamDim);
            g.drawText (name, cell.withTrimmedLeft (8), juce::Justification::centredLeft, false);

            juce::String delta ("--");
            auto deltaColour = colours::creamDim;

            if (meters.lufsI > -99.0f)
            {
                const auto d = meters.lufsI - targetLufs;
                delta = (d >= 0.0f ? "+" : "") + juce::String (d, 1);
                deltaColour = std::abs (d) <= kTargetToleranceLu ? colours::cueTeal
                            : d > 0.0f                           ? colours::cueEmber
                                                                 : colours::creamDim;
            }

            g.setFont (monoFont (10.0f, true));
            g.setColour (deltaColour);
            g.drawText (delta, cell, juce::Justification::centredRight, false);
        }

        //======================================================================
        static int captionWidth (int blockWidth) noexcept
        {
            return juce::jlimit (34, 56, blockWidth / 5);
        }

        void drawCorrelation (juce::Graphics& g, juce::Rectangle<int> block) const
        {
            auto caption = block.removeFromLeft (captionWidth (block.getWidth()));

            g.setFont (monoFont (9.0f));
            g.setColour (colours::creamDim);
            g.drawText ("CORR", caption, juce::Justification::centredLeft, false);

            auto ends = block.removeFromBottom (10);
            auto bar = block.withTrimmedBottom (1);

            g.setColour (colours::slot);
            g.fillRect (bar);
            g.setColour (colours::line);
            g.drawRect (bar, 1);

            const auto midX = (float) bar.getCentreX();
            const auto cw   = (float) bar.getWidth() * 0.5f
                                * juce::jlimit (-1.0f, 1.0f, meters.correlation);
            g.setColour (meters.correlation >= 0.0f ? colours::cueTeal : colours::cueEmber);
            if (cw >= 0.0f)
                g.fillRect (midX, (float) bar.getY() + 1.0f, cw, (float) bar.getHeight() - 2.0f);
            else
                g.fillRect (midX + cw, (float) bar.getY() + 1.0f, -cw, (float) bar.getHeight() - 2.0f);

            // Centre notch: mono content sits here, and drifting left of it is
            // the phase problem the meter exists to catch.
            g.setColour (colours::creamDim.withAlpha (0.5f));
            g.drawLine (midX, (float) bar.getY(), midX, (float) bar.getBottom(), 1.0f);

            g.setFont (monoFont (8.0f));
            g.setColour (colours::creamDim);
            g.drawText ("-1", ends.withWidth (18), juce::Justification::centredLeft, false);
            g.drawText ("0",  ends, juce::Justification::centredTop, false);
            g.drawText ("+1", ends.withTrimmedLeft (ends.getWidth() - 18),
                        juce::Justification::centredRight, false);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterPanel)
    };
}
