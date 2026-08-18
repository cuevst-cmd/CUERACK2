#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include "DSP/MeterProbe.h"

namespace cue
{
    // ========================================================================
    // Master: IN/OUT trims + the mastering meter suite:
    //   - peak L/R bars with peak-hold (dB scale, hot zone above -3)
    //   - LUFS momentary / short-term / integrated (BS.1770). RST clears
    //     integrated and the true-peak hold; M and S keep running.
    //   - max true peak in dBTP against the -1 dBTP streaming ceiling
    //   - delivery ruler: integrated against the Apple Music (-16 LUFS) and
    //     Spotify (-14 LUFS) normalisation targets, with the offset each
    //     platform would apply spelled out underneath
    //   - stereo correlation bar (-1 .. +1)
    //
    // The right-hand column is narrow (~70 px at the default editor size), so
    // values are drawn bare and right-aligned; the unit belongs to the row
    // label, not the number. Anything with a " LUFS" suffix glued on clips.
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

        // Ruler span, tight enough around the two targets to be readable in a
        // ~70 px column. Values outside clamp to the ends.
        static constexpr float kRulerMinLufs = -20.0f;
        static constexpr float kRulerMaxLufs = -10.0f;

        static constexpr int kHeaderH  = 14;
        static constexpr int kRowTop   = 16;
        static constexpr int kRowPitch = 20;
        static constexpr int kLabelW   = 22;
        static constexpr int kNumRows  = 4;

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
            const int knobAreaH = juce::jlimit (46, 86, juce::roundToInt ((float) area.getHeight() * 0.30f));
            auto knobs = area.removeFromBottom (knobAreaH);
            const int c2 = knobs.getWidth() / 2;
            const int knobSize = juce::jlimit (32, 50, knobAreaH - 16);
            placeKnob (inTrim,  knobs.removeFromLeft (c2), knobSize);
            placeKnob (outTrim, knobs, knobSize);

            metersRect = area;

            // RST sits in the header strip above the first readout row, so it
            // cannot overlap a value however narrow the column gets.
            const auto right = metersRect.withTrimmedLeft (metersRect.getWidth() / 2);
            resetButton.setBounds (right.getRight() - 34, metersRect.getY(), 32, kHeaderH);
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (metersRect.getWidth() < 40 || metersRect.getHeight() < 30)
                return;

            auto r = metersRect.reduced (2, 2);

            // ---- peak bars (left half) -----------------------------------
            auto barsArea = r.removeFromLeft (r.getWidth() / 2).reduced (2, 0);
            const bool showScale = (barsArea.getWidth() >= 36);
            auto scale = showScale ? barsArea.removeFromRight (20) : juce::Rectangle<int>();
            const auto barW = juce::jmax (4, (barsArea.getWidth() - 4) / 2);

            const auto dbToY = [&] (float db)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                return (float) barsArea.getBottom() - frac * (float) barsArea.getHeight();
            };

            const auto drawBar = [&] (juce::Rectangle<int> zone, float lin, float hold)
            {
                g.setColour (colours::slot);
                g.fillRect (zone);

                const auto db   = juce::Decibels::gainToDecibels (lin, -60.0f);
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

                const auto holdDb = juce::Decibels::gainToDecibels (hold, -60.0f);
                g.setColour (holdDb > -1.0f ? colours::cueEmber : colours::cream);
                g.fillRect ((float) zone.getX(), dbToY (holdDb) - 1.0f, (float) zone.getWidth(), 2.0f);

                g.setColour (colours::line);
                g.drawRect (zone, 1);
            };

            auto zoneL = barsArea.removeFromLeft (barW);
            barsArea.removeFromLeft (juce::jmin (4, barsArea.getWidth() - barW));
            auto zoneR = barsArea.removeFromLeft (barW);
            drawBar (zoneL, barL, holdL);
            drawBar (zoneR, barR, holdR);

            if (showScale && metersRect.getHeight() > 80)
            {
                g.setFont (monoFont (7.5f));
                g.setColour (colours::creamDim);
                for (auto db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f })
                    g.drawText (juce::String ((int) db), scale.getX() + 1, (int) dbToY (db) - 4, 18, 8,
                                juce::Justification::centredLeft, false);
            }

            if (metersRect.getHeight() > 60)
            {
                g.setFont (monoFont (8.0f));
                g.setColour (colours::creamDim);
                g.drawText ("L", zoneL.getX(), metersRect.getBottom() - 12, barW, 10, juce::Justification::centred, false);
                g.drawText ("R", zoneR.getX(), metersRect.getBottom() - 12, barW, 10, juce::Justification::centred, false);
            }

            // ---- loudness readouts (right half) ---------------------------
            const auto right = r.reduced (2, 0);

            g.setFont (monoFont (metersRect.getHeight() < 120 ? 7.0f : 8.0f));
            g.setColour (colours::creamDim);
            g.drawText ("LUFS", right.getX(), metersRect.getY(), 34, kHeaderH,
                        juce::Justification::centredLeft, false);

            const int availableReadoutH = metersRect.getHeight() - kHeaderH - (metersRect.getHeight() > 140 ? 28 : 10);
            const int dynamicRowPitch = juce::jlimit (13, 20, availableReadoutH / kNumRows);
            const int rowTopOffset = juce::jmin (kRowTop, kHeaderH + 2);

            const auto readout = [&] (const juce::String& label, const juce::String& value,
                                      juce::Colour valueColour, int row)
            {
                const juce::Rectangle<int> rowRect (right.getX(),
                                                    metersRect.getY() + rowTopOffset + row * dynamicRowPitch,
                                                    right.getWidth(), dynamicRowPitch - 1);
                g.setFont (monoFont (dynamicRowPitch > 16 ? 9.5f : 8.0f));
                g.setColour (colours::creamDim);
                g.drawText (label, rowRect.withWidth (kLabelW), juce::Justification::centredLeft, false);

                g.setFont (monoFont (dynamicRowPitch > 16 ? 12.0f : 10.0f, true));
                g.setColour (valueColour);
                g.drawText (value, rowRect.withTrimmedLeft (kLabelW),
                            juce::Justification::centredRight, false);
            };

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
            const auto tpColour = tp <= -99.0f                  ? colours::creamDim
                                : tp > kTruePeakCeilingDbtp     ? colours::cueEmber   // over ceiling
                                : tp > kTruePeakCeilingDbtp - 1.0f ? colours::cueSand // close to it
                                                                : colours::cream;

            readout ("M",   value1dp (meters.lufsM), colours::cream, 0);
            readout ("S",   value1dp (meters.lufsS), colours::cream, 1);
            readout ("INT", value1dp (meters.lufsI), integratedColour (meters.lufsI), 2);
            readout ("TP",  value1dp (tp),           tpColour,       3);

            // ---- delivery ruler + correlation, anchored to the bottom ------
            const int corrH = juce::jlimit (8, 12, metersRect.getHeight() / 15);
            const juce::Rectangle<int> corrRect (right.getX(), metersRect.getBottom() - corrH - 12,
                                                 right.getWidth() - 2, corrH);
            const juce::Rectangle<int> rulerRect (right.getX(), corrRect.getY() - 36,
                                                  right.getWidth() - 2, 8);

            const auto rowsBottom = metersRect.getY() + rowTopOffset + kNumRows * dynamicRowPitch;
            if (rulerRect.getY() - 6 > rowsBottom && metersRect.getHeight() > 180)
            {
                drawDeliveryRuler (g, rulerRect);
                drawTargetLegend (g, "APPLE",   kAppleTargetLufs,   colours::cueSky,
                                  rulerRect.getX(), rulerRect.getRight(), corrRect.getY() - 26);
                drawTargetLegend (g, "SPOTIFY", kSpotifyTargetLufs, colours::cueTeal,
                                  rulerRect.getX(), rulerRect.getRight(), corrRect.getY() - 14);
            }

            if (corrRect.getY() > rowsBottom && metersRect.getHeight() > 100)
            {
                g.setColour (colours::slot);
                g.fillRect (corrRect);
                g.setColour (colours::line);
                g.drawRect (corrRect, 1);

                const auto midX = (float) corrRect.getCentreX();
                const auto cw   = (float) corrRect.getWidth() * 0.5f * juce::jlimit (-1.0f, 1.0f, meters.correlation);
                g.setColour (meters.correlation >= 0.0f ? colours::cueTeal : colours::cueEmber);
                if (cw >= 0.0f)
                    g.fillRect (midX, (float) corrRect.getY() + 1.0f, cw, (float) corrRect.getHeight() - 2.0f);
                else
                    g.fillRect (midX + cw, (float) corrRect.getY() + 1.0f, -cw, (float) corrRect.getHeight() - 2.0f);

                g.setFont (monoFont (7.5f));
                g.setColour (colours::creamDim);
                g.drawText ("-1", corrRect.getX(), corrRect.getBottom() + 1, 16, 9, juce::Justification::left, false);
                g.drawText ("CORR", corrRect, juce::Justification::centredTop, false);
                g.drawText ("+1", corrRect.getRight() - 16, corrRect.getBottom() + 1, 16, 9, juce::Justification::right, false);
            }
        }

        // Horizontal -20..-10 LUFS scale carrying both platform targets and a
        // marker for the current integrated reading, so the delivery decision
        // is a glance rather than arithmetic.
        void drawDeliveryRuler (juce::Graphics& g, juce::Rectangle<int> rect) const
        {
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

            if (meters.lufsI > -99.0f)
            {
                const auto x = lufsToX (meters.lufsI);
                juce::Path marker;
                marker.addTriangle (x, (float) rect.getY() - 1.0f,
                                    x - 4.0f, (float) rect.getY() - 7.0f,
                                    x + 4.0f, (float) rect.getY() - 7.0f);
                g.setColour (colours::cueWhite);
                g.fillPath (marker);
            }
        }

        // "APPLE  +2.6" — the offset the platform applies to the current
        // integrated reading. Positive means it gets turned down by that much.
        void drawTargetLegend (juce::Graphics& g, const juce::String& name, float targetLufs,
                               juce::Colour swatch, int x, int rightEdge, int y) const
        {
            g.setColour (swatch);
            g.fillRect (x, y + 3, 4, 5);

            g.setFont (monoFont (8.0f));
            g.setColour (colours::creamDim);
            g.drawText (name, x + 8, y, rightEdge - x - 8, 11, juce::Justification::centredLeft, false);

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

            g.setColour (deltaColour);
            g.drawText (delta, x, y, rightEdge - x, 11, juce::Justification::centredRight, false);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterPanel)
    };
}
