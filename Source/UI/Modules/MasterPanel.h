#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include "DSP/MeterProbe.h"

#include <array>
#include <cmath>

namespace cue
{
    // ========================================================================
    // Master: IN/OUT trims + the mastering meter suite:
    //   - segmented peak L/R ladders with a latching clip cap, peak-hold, a
    //     dBFS scale, the -1 dBTP delivery ceiling marked across both bars,
    //     and the held value printed under each bar
    //   - LUFS momentary / short-term / integrated (BS.1770) and max true
    //     peak in dBTP. RST clears integrated, the true-peak hold, the clip
    //     latches and the history trace; M and S keep running.
    //   - a 50-second short-term loudness trace with the streaming delivery
    //     window shaded across it, so the shape of the mix over time is
    //     visible rather than just its instantaneous number
    //   - STREAMING TARGET block: the delivery ruler plus one row per
    //     platform spelling out the published requirement (Apple Music
    //     -16 LUFS, Spotify -14 LUFS, both -1 dBTP) and the playback gain
    //     each would apply to the current integrated reading
    //   - stereo correlation bar (-1 .. +1) with its numeric value
    //
    // The panel holds a pinned slot in the bottom-right of the rack, so it has
    // a known, generous width instead of whatever a weighted reflow left over.
    // Everything is laid out from a single top-down stack in layoutContent()
    // and merely drawn in paintContent(); type sizes scale with the block they
    // land in, and the optional blocks drop out cleanly, largest-first, if the
    // window is squeezed short.
    // Fed by the editor via setMeterSource(); always in circuit.
    // ========================================================================
    class MasterPanel final : public ModulePanel,
                              private juce::Timer
    {
    public:
        explicit MasterPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "MASTER", nullptr, colours::cueWhite)
        {
            history.fill (kInvalidLufs);

            addAndMakeVisible (resetButton);
            resetButton.setButtonText ("RST");
            resetButton.setTooltip ("Reset integrated loudness, true-peak hold, clip latches and the trace");
            resetButton.onClick = [this]
            {
                // RST means "start a new measurement pass", so everything the
                // panel holds locally goes with the integrated reading. The
                // trace in particular would otherwise show the discarded take
                // beside the new one on the same axis.
                clipL = clipR = false;
                holdL = holdR = 0.0f;
                history.fill (kInvalidLufs);
                historyPos = historyFilled = historyTick = 0;

                if (onResetIntegrated != nullptr)
                    onResetIntegrated();

                repaint();
            };
        }

        void setMeterSource (std::function<dsp::MasterMeters()> source,
                             std::function<void()> resetIntegrated)
        {
            meterSource       = std::move (source);
            onResetIntegrated = std::move (resetIntegrated);
            startTimerHz (kTimerHz);
        }

    private:
        // ---- streaming delivery requirements --------------------------------
        // Both platforms publish an integrated loudness target and a -1 dBTP
        // ceiling. The ceiling is the harder requirement: lossy codecs (AAC,
        // Ogg Vorbis) reconstruct inter-sample peaks above the sample peaks
        // they were encoded from, so a master sitting at 0 dBFS clips on
        // decode even though the delivered file never does.
        //
        // The target is a normalisation reference, not a rule - a master
        // louder than the target is played back quieter, it is not rejected.
        // What is actually lost by mixing louder is dynamic range, which is
        // why the panel states the gain each platform would apply rather than
        // passing or failing the mix.
        static constexpr float kAppleTargetLufs     = -16.0f;   // Apple Music / Sound Check
        static constexpr float kSpotifyTargetLufs   = -14.0f;   // Spotify (also YouTube, TIDAL, Amazon)
        static constexpr float kTruePeakCeilingDbtp = -1.0f;
        static constexpr float kTargetToleranceLu   = 0.5f;

        // Ruler span, tight enough around the two targets to stay readable.
        static constexpr float kRulerMinLufs = -20.0f;
        static constexpr float kRulerMaxLufs = -10.0f;

        // Meter floor for the peak bars.
        static constexpr float kBarFloorDb = -60.0f;

        // Anything at or below this is "no valid reading yet" - the probe
        // publishes -100 for a window it has not filled.
        static constexpr float kInvalidLufs = -99.0f;

        // ---- short-term loudness trace --------------------------------------
        static constexpr int kTimerHz              = 20;
        static constexpr int kHistoryTicksPerPoint = 4;    // -> one point every 200 ms
        static constexpr int kHistorySize          = 250;  // -> exactly 50 s of trace
        static constexpr int kHistorySeconds       = kHistorySize * kHistoryTicksPerPoint / kTimerHz;
        static constexpr float kTraceFloorLufs     = -30.0f;
        static constexpr float kTraceCeilLufs      = -6.0f;

        // Block heights. The meter block takes whatever is left over, so it is
        // the one that grows with the window.
        //
        // These are sized for legible type, not for density. At the default
        // 1240x700 editor the pinned slot leaves this panel about 237 px of
        // content height, which is not enough for every block at a readable
        // size - so the budget below spends it on the meters and the target
        // numbers, and lets the ruler, correlation and trace appear as the
        // window grows rather than shrinking the type to fit them all in.
        static constexpr int kTrimsH       = 74;
        static constexpr int kCorrH        = 30;
        static constexpr int kTargetsH     = 76;   // ruler + one row per platform
        static constexpr int kTargetsMinH  = 58;   // both rows, ruler dropped
        static constexpr int kHistoryH     = 68;
        static constexpr int kBlockGap     = 6;
        static constexpr int kMinMetersH   = 94;
        static constexpr int kMeterHeadH   = 18;
        static constexpr int kBarCaptionH  = 19;
        static constexpr int kClipCapH     = 8;

        juce::Slider& inTrim  { addKnob (pid::masterIn,  "IN", " DB") };
        juce::Slider& outTrim { addKnob (pid::masterOut, "OUT", " DB") };
        juce::TextButton resetButton;

        std::function<dsp::MasterMeters()> meterSource;
        std::function<void()> onResetIntegrated;

        dsp::MasterMeters meters;
        float holdL = 0.0f, holdR = 0.0f, barL = 0.0f, barR = 0.0f;
        bool clipL = false, clipR = false;

        std::array<float, (size_t) kHistorySize> history;
        int historyPos = 0, historyFilled = 0, historyTick = 0;

        // Laid out once per resize, drawn every meter tick.
        juce::Rectangle<int> liveArea, headerRect, barsRect, clipRect, scaleRect,
                             barCaptionRect, readoutRect, historyRect, targetsRect, corrRect;
        int readoutPitch = 24, readoutTop = 0, readoutCols = 2;
        bool targetsCompact = false;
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

            // The clip caps latch. A hold that decays is exactly what hides the
            // single over-sample forty seconds into the take.
            clipL = clipL || meters.peakL >= 1.0f;
            clipR = clipR || meters.peakR >= 1.0f;

            if (++historyTick >= kHistoryTicksPerPoint)
            {
                historyTick = 0;
                history[(size_t) historyPos] = meters.lufsS;
                historyPos = (historyPos + 1) % kHistorySize;
                historyFilled = juce::jmin (kHistorySize, historyFilled + 1);
            }

            repaint (liveArea);
        }

        //======================================================================
        void layoutContent (juce::Rectangle<int> area) override
        {
            headerRect = barsRect = clipRect = scaleRect = barCaptionRect = {};
            readoutRect = historyRect = targetsRect = corrRect = {};
            targetsCompact = false;

            // ---- trims row, anchored to the bottom -----------------------
            // A quarter, not a third: on a short panel two trim knobs have no
            // business taking a third of it away from the meters, and 56 px
            // still leaves a 38 px knob under an 11 pt label.
            const int trimsH = juce::jlimit (56, kTrimsH, area.getHeight() / 4);
            layoutTrims (area.removeFromBottom (trimsH));
            area.removeFromBottom (kBlockGap);

            // Everything above the trims is meter, and every bit of it is
            // repainted on the 20 Hz tick.
            liveArea = area;

            // ---- budget the optional blocks ------------------------------
            // Priority order, because the panel has to survive a short window:
            // the meter block always wins, then the streaming targets (they
            // are the reason the block exists), then correlation, and the
            // trace last since it is both the tallest and the most redundant -
            // its information is in the short-term readout either way.
            int spare = area.getHeight() - kMinMetersH;
            int targetsH = 0;

            // The compact variant drops the ruler, not a platform row: the
            // published numbers are the point of the block and the ruler is
            // the ornament on top of them.
            if (spare >= kTargetsH + kBlockGap)              targetsH = kTargetsH;
            else if (spare >= kTargetsMinH + kBlockGap)      targetsH = kTargetsMinH;

            if (targetsH > 0)
            {
                targetsCompact = targetsH < kTargetsH;
                spare -= targetsH + kBlockGap;
            }

            const bool wantCorr = spare >= kCorrH + kBlockGap;
            if (wantCorr)
                spare -= kCorrH + kBlockGap;

            const bool wantHistory = spare >= kHistoryH + kBlockGap;

            // ---- carve them off, bottom-up -------------------------------
            if (wantCorr)
            {
                corrRect = area.removeFromBottom (kCorrH);
                area.removeFromBottom (kBlockGap);
            }

            if (targetsH > 0)
            {
                targetsRect = area.removeFromBottom (targetsH);
                area.removeFromBottom (kBlockGap);
            }

            if (wantHistory)
            {
                historyRect = area.removeFromBottom (kHistoryH);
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

            // 42%: the readout column now carries the largest type on the
            // panel and needs the width more than a third bar's worth of
            // ladder would.
            const int barsW = juce::jlimit (96, 200,
                                            juce::roundToInt ((float) meterBlock.getWidth() * 0.42f));
            barsRect = meterBlock.removeFromLeft (barsW);
            meterBlock.removeFromLeft (kBlockGap);
            readoutRect = meterBlock;

            if (barsRect.getHeight() >= 76)
                barCaptionRect = barsRect.removeFromBottom (kBarCaptionH);
            scaleRect = barsRect.removeFromRight (juce::jlimit (28, 40, barsW / 4));

            // Clip caps sit above the ladder rather than on it, so a latched
            // over is never mistaken for the top segment simply being lit.
            if (barsRect.getHeight() >= 84)
            {
                clipRect = barsRect.removeFromTop (kClipCapH);
                barsRect.removeFromTop (2);
            }

            // Four numbers in one column meant a quarter of the block's height
            // each, which is what made them unreadable: the panel is landscape
            // and the height is the scarce axis, so once the column is wide
            // enough they go into a 2x2 grid instead. That doubles the pitch,
            // and the value type scales straight off it - about 28 pt at the
            // default window against 13 pt for the old stack.
            readoutCols = readoutRect.getWidth() >= 150 ? 2 : 1;
            const int rows = 4 / readoutCols;

            // The pitch has no floor the column cannot honour: at the editor's
            // minimum size a fixed one pushed the last row out of its own well
            // and into the trim knobs.
            readoutPitch = juce::jlimit (11, 62, readoutRect.getHeight() / rows);
            readoutTop = readoutRect.getY()
                           + juce::jmax (0, (readoutRect.getHeight() - readoutPitch * rows) / 2);

            // Values are at most five glyphs ("-18.4"), and monospaced advance
            // is about 0.6 em, so the cell's width caps the type as hard as its
            // height does. Whichever binds, binds.
            const float cellW = (float) (readoutRect.getWidth() / readoutCols);
            const float valueRoom = readoutCols == 2 ? cellW - 14.0f : cellW * 0.5f;

            labelFont = juce::jlimit (8.5f, 13.0f, (float) readoutPitch * (readoutCols == 2 ? 0.26f : 0.42f));

            // In the grid the caption sits above the value, so the value's own
            // box is what is left of the pitch - not the pitch. Without this
            // term a short cell prints 17 pt digits into 12 px and clips them.
            const float valueBoxH = readoutCols == 2
                                      ? (float) readoutPitch - 6.0f - (labelFont + 3.0f)
                                      : (float) readoutPitch;

            valueFont = juce::jlimit (11.0f, 30.0f,
                                      juce::jmin (juce::jmin ((float) readoutPitch * (readoutCols == 2 ? 0.56f : 0.62f),
                                                              valueRoom / 3.0f),
                                                  valueBoxH * 0.95f));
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
                g.setFont (monoFont (11.0f));
                g.setColour (colours::creamDim.withAlpha (0.8f));
                g.drawText ("PEAK  dBFS", headerRect.withWidth (barsRect.getWidth() + scaleRect.getWidth()),
                            juce::Justification::centredLeft, false);
                g.drawText ("LOUDNESS", headerRect.withLeft (readoutRect.getX()),
                            juce::Justification::centredLeft, false);
            }

            drawPeakBars (g);
            drawReadouts (g);

            if (! historyRect.isEmpty())
                drawHistory (g, historyRect);

            if (! targetsRect.isEmpty())
                drawTargets (g, targetsRect);

            if (! corrRect.isEmpty())
                drawCorrelation (g, corrRect);
        }

        //======================================================================
        // Ladder colour by level. The top zone starts at the -1 dBTP delivery
        // ceiling rather than at 0 dBFS, so the bar turns hot at the point the
        // master stops being deliverable, not at the point it clips.
        static juce::Colour ladderColour (float db) noexcept
        {
            if (db >= kTruePeakCeilingDbtp) return colours::cueOrange;
            if (db >= -3.0f)                return colours::cueEmber;
            if (db >= -12.0f)               return colours::cueSand;
            return colours::cream;
        }

        void drawPeakBars (juce::Graphics& g) const
        {
            const auto ladder = barsRect;

            const auto dbToY = [&] (float db)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f, (db - kBarFloorDb) / -kBarFloorDb);
                return (float) ladder.getBottom() - frac * (float) ladder.getHeight();
            };

            const auto barW = juce::jmax (6, (ladder.getWidth() - 6) / 2);
            const auto gapW = juce::jmin (6, juce::jmax (0, ladder.getWidth() - 2 * barW));
            const auto zoneL = ladder.withWidth (barW);
            const auto zoneR = ladder.withWidth (barW).withX (ladder.getX() + barW + gapW);

            // ---- latching clip caps --------------------------------------
            if (! clipRect.isEmpty())
            {
                const auto cap = [&] (int x, bool lit)
                {
                    const juce::Rectangle<int> r (x, clipRect.getY(), barW, clipRect.getHeight());
                    g.setColour (lit ? colours::cueOrange : colours::slot);
                    g.fillRect (r);
                    g.setColour (lit ? colours::cueOrange : colours::line);
                    g.drawRect (r, 1);
                };

                cap (zoneL.getX(), clipL);
                cap (zoneR.getX(), clipR);

                if (scaleRect.getWidth() >= 16)
                {
                    g.setFont (monoFont (9.0f, true));
                    g.setColour ((clipL || clipR) ? colours::cueOrange : colours::creamDim.withAlpha (0.6f));
                    g.drawText ("CLIP", scaleRect.withY (clipRect.getY()).withHeight (clipRect.getHeight())
                                                 .withTrimmedLeft (3),
                                juce::Justification::centredLeft, false);
                }
            }

            // ---- the ladders ---------------------------------------------
            // Segments rather than a solid fill: the unlit run stays faintly
            // visible, so the meter reads as an instrument at rest instead of
            // an empty slot, and the eye can count level off it without the
            // scale.
            const int segPitch = 4;                       // 3 px segment + 1 px gap
            const int segments = juce::jmax (1, ladder.getHeight() / segPitch);

            const auto drawLadder = [&] (juce::Rectangle<int> zone, float lin, float hold,
                                         const juce::String& channel)
            {
                g.setColour (colours::slot);
                g.fillRect (zone);

                const auto db = juce::Decibels::gainToDecibels (lin, kBarFloorDb);

                for (int i = 0; i < segments; ++i)
                {
                    // dB at the segment's centre decides both its colour and
                    // whether the current level has reached it.
                    const auto frac  = ((float) i + 0.5f) / (float) segments;
                    const auto segDb = kBarFloorDb + frac * -kBarFloorDb;
                    const auto lit   = db >= segDb;
                    const auto c     = ladderColour (segDb);

                    g.setColour (lit ? c.withAlpha (0.92f) : c.withAlpha (0.09f));
                    g.fillRect (zone.getX() + 1, zone.getBottom() - (i + 1) * segPitch + 1,
                                zone.getWidth() - 2, segPitch - 1);
                }

                // Peak-hold, drawn continuous so it reads as a measurement
                // rather than as one more lit segment.
                const auto holdDb = juce::Decibels::gainToDecibels (hold, kBarFloorDb);
                if (holdDb > kBarFloorDb)
                {
                    g.setColour (ladderColour (holdDb).withAlpha (0.95f));
                    g.fillRect ((float) zone.getX(), dbToY (holdDb) - 1.5f,
                                (float) zone.getWidth(), 3.0f);
                }

                g.setColour (colours::line);
                g.drawRect (zone, 1);

                if (zone.getWidth() >= 18)
                {
                    g.setFont (monoFont (juce::jlimit (10.0f, 13.5f, (float) zone.getWidth() * 0.30f), true));
                    g.setColour (colours::creamDim.withAlpha (0.85f));
                    g.drawText (channel, zone.withHeight (14).translated (0, 2),
                                juce::Justification::centred, false);
                }
            };

            drawLadder (zoneL, barL, holdL, "L");
            drawLadder (zoneR, barR, holdR, "R");

            // ---- the -1 dBTP delivery ceiling, across both ladders --------
            // Both platforms want the master under -1 dBTP. These ladders read
            // sample peak, which is the lower bound of true peak - staying
            // under the line is necessary but not sufficient, and the TP
            // readout is what settles it. Drawn anyway because it is the line
            // the fader is being ridden against; everything above it is margin
            // the codec will spend for you.
            {
                const auto ceilY = dbToY (kTruePeakCeilingDbtp);
                const float dashes[] = { 3.0f, 3.0f };
                g.setColour (colours::cueSand.withAlpha (0.75f));
                g.drawDashedLine ({ (float) ladder.getX(), ceilY, (float) ladder.getRight(), ceilY },
                                  dashes, 2, 1.0f);
            }

            // ---- scale ----------------------------------------------------
            // Labelled every few dB near the top where the decisions are made
            // and sparser below where it is only orientation.
            if (scaleRect.getWidth() >= 16)
            {
                const auto scaleFont = juce::jlimit (9.5f, 12.5f, (float) scaleRect.getWidth() * 0.42f);
                const auto labelH = scaleFont + 2.0f;

                // Bounds built with jmax so they can never invert: on a bar
                // shorter than one label, `bottom - labelH` lands above `top`
                // and jlimit asserts once per scale mark, every repaint.
                const auto topLimit = (float) ladder.getY();
                const auto bottomLimit = juce::jmax (topLimit, (float) ladder.getBottom() - labelH);

                // Ticks are always drawn; a label is only drawn if it clears
                // the one above it. On any realistic bar 0 and -1 are a couple
                // of pixels apart and would print on top of each other, which
                // is why the ceiling is listed first: whichever mark comes
                // first in this list keeps its label, and -1 dBTP is the one
                // worth reading.
                auto lastLabelY = -1000.0f;

                for (auto db : { kTruePeakCeilingDbtp, 0.0f, -3.0f, -6.0f, -12.0f,
                                 -18.0f, -24.0f, -36.0f, -48.0f })
                {
                    const auto marked = juce::approximatelyEqual (db, kTruePeakCeilingDbtp);
                    const auto lineY = dbToY (db);

                    g.setColour (marked ? colours::cueSand.withAlpha (0.8f) : colours::line);
                    g.drawLine ((float) scaleRect.getX() - 2.0f, lineY,
                                (float) scaleRect.getX() + 2.0f, lineY, 1.0f);

                    const auto textY = juce::jlimit (topLimit, bottomLimit, lineY - labelH * 0.5f);
                    if (textY - lastLabelY < labelH)
                        continue;
                    lastLabelY = textY;

                    g.setFont (monoFont (scaleFont));
                    g.setColour (marked ? colours::cueSand : colours::creamDim);
                    g.drawText (juce::String ((int) db),
                                juce::Rectangle<float> ((float) scaleRect.getX() + 4.0f, textY,
                                                        (float) scaleRect.getWidth() - 4.0f, labelH),
                                juce::Justification::centredLeft, false);
                }
            }

            // ---- held value under each bar -------------------------------
            // The number a mastering pass actually writes down, rather than
            // one read off a bar by eye.
            if (! barCaptionRect.isEmpty())
            {
                const auto heldText = [] (float lin)
                {
                    const auto db = juce::Decibels::gainToDecibels (lin, kBarFloorDb);
                    return db <= kBarFloorDb ? juce::String ("--.-") : juce::String (db, 1);
                };

                const auto heldColour = [] (float lin, bool clipped)
                {
                    if (clipped)
                        return colours::cueOrange;
                    const auto db = juce::Decibels::gainToDecibels (lin, kBarFloorDb);
                    return db > kTruePeakCeilingDbtp ? colours::cueEmber : colours::creamDim;
                };

                g.setFont (monoFont (juce::jlimit (10.0f, 13.5f, (float) barW * 0.28f), true));
                g.setColour (heldColour (holdL, clipL));
                g.drawText (heldText (holdL), zoneL.getX() - 3, barCaptionRect.getY(),
                            barW + 6, barCaptionRect.getHeight(), juce::Justification::centred, false);
                g.setColour (heldColour (holdR, clipR));
                g.drawText (heldText (holdR), zoneR.getX() - 3, barCaptionRect.getY(),
                            barW + 6, barCaptionRect.getHeight(), juce::Justification::centred, false);
            }
        }

        //======================================================================
        void drawReadouts (juce::Graphics& g) const
        {
            const auto value1dp = [] (float v)
            {
                return v <= kInvalidLufs ? juce::String ("--.-") : juce::String (v, 1);
            };

            // Integrated decides how a platform renormalises the release, so it
            // carries the delivery verdict. Ember is "both platforms will turn
            // this down", not "wrong" - see the note above the targets.
            const auto integratedColour = [&] (float v)
            {
                if (v <= kInvalidLufs)
                    return colours::creamDim;
                if (v > kSpotifyTargetLufs + kTargetToleranceLu)
                    return colours::cueEmber;      // above both targets
                if (v < kAppleTargetLufs - kTargetToleranceLu)
                    return colours::creamDim;      // below both targets
                return colours::cueTeal;           // inside the delivery window
            };

            const auto tp = meters.truePeakMaxDbtp;
            const auto tpColour = tp <= kInvalidLufs                ? colours::creamDim
                                : tp > kTruePeakCeilingDbtp        ? colours::cueEmber   // over ceiling
                                : tp > kTruePeakCeilingDbtp - 1.0f ? colours::cueSand    // close to it
                                                                   : colours::cream;

            // A recessed well behind the numbers: it reads as one instrument
            // display rather than four captions floating on the plate.
            const int rows = 4 / readoutCols;
            const juce::Rectangle<int> well (readoutRect.getX(), readoutTop,
                                             readoutRect.getWidth(), readoutPitch * rows);
            g.setColour (colours::slot);
            g.fillRoundedRectangle (well.toFloat(), 3.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (well.toFloat().reduced (0.5f), 3.0f, 1.0f);

            // M and S are "what it is doing now"; INT and TP are "what ships",
            // which is why the divider between them is the strong one - the
            // mid-grid rule in the 2x2, the third rule in the stack.
            const auto cellFor = [&] (int index)
            {
                const int col = readoutCols == 2 ? index % 2 : 0;
                const int row = readoutCols == 2 ? index / 2 : index;
                return juce::Rectangle<int> (well.getX() + col * (well.getWidth() / readoutCols),
                                             well.getY() + row * readoutPitch,
                                             well.getWidth() / readoutCols, readoutPitch);
            };

            // Grid: caption (label left, unit right) over a large right-aligned
            // value. Stacking them is what buys the value its type size - on one
            // line the label and unit take half the cell.
            const auto gridCell = [&] (int index, const juce::String& label, const juce::String& value,
                                       const juce::String& unit, juce::Colour valueColour)
            {
                auto cell = cellFor (index).reduced (7, 3);
                auto caption = cell.removeFromTop (juce::roundToInt (labelFont) + 3);

                g.setFont (monoFont (labelFont, true));
                g.setColour (colours::creamDim);
                g.drawText (label, caption, juce::Justification::centredLeft, false);

                g.setFont (monoFont (labelFont * 0.86f));
                g.setColour (colours::creamDim.withAlpha (0.7f));
                g.drawText (unit, caption, juce::Justification::centredRight, false);

                g.setFont (monoFont (valueFont, true));
                g.setColour (valueColour);
                g.drawText (value, cell, juce::Justification::centredRight, false);
            };

            // Stack: label, value and unit on one line. Only reached when the
            // column is too narrow to split, where the grid's cells would be
            // narrower than the numbers they hold.
            const auto stackRow = [&] (int index, const juce::String& label, const juce::String& value,
                                       const juce::String& unit, juce::Colour valueColour)
            {
                auto cell = cellFor (index).reduced (6, 0);
                const int labelW = juce::jlimit (26, 48, cell.getWidth() / 4);
                const int unitW  = cell.getWidth() >= 150
                                     ? juce::jlimit (28, 46, cell.getWidth() / 5) : 0;

                g.setFont (monoFont (labelFont, true));
                g.setColour (colours::creamDim);
                g.drawText (label, cell.withWidth (labelW), juce::Justification::centredLeft, false);

                if (unitW > 0)
                {
                    g.setFont (monoFont (labelFont * 0.86f));
                    g.setColour (colours::creamDim.withAlpha (0.7f));
                    g.drawText (unit, cell.removeFromRight (unitW),
                                juce::Justification::centredRight, false);
                }

                g.setFont (monoFont (valueFont, true));
                g.setColour (valueColour);
                g.drawText (value, cell.withTrimmedLeft (labelW),
                            juce::Justification::centredRight, false);
            };

            const auto put = [&] (int index, const juce::String& label, const juce::String& value,
                                  const juce::String& unit, juce::Colour valueColour)
            {
                if (readoutCols == 2)
                    gridCell (index, label, value, unit, valueColour);
                else
                    stackRow (index, label, value, unit, valueColour);
            };

            put (0, "M",   value1dp (meters.lufsM), "LUFS", colours::cream);
            put (1, "S",   value1dp (meters.lufsS), "LUFS", colours::cream);
            put (2, "INT", value1dp (meters.lufsI), "LUFS", integratedColour (meters.lufsI));
            put (3, "TP",  value1dp (tp),           "dBTP", tpColour);

            // Rules last, so they sit over the well rather than under a value's
            // descender.
            for (int r = 1; r < rows; ++r)
            {
                const auto y = (float) (well.getY() + r * readoutPitch);
                const bool strong = r * readoutCols == 2;
                g.setColour (colours::line.withAlpha (strong ? 0.85f : 0.35f));
                g.drawLine ((float) well.getX() + 4.0f, y, (float) well.getRight() - 4.0f, y, 1.0f);
            }

            if (readoutCols == 2)
            {
                const auto x = (float) well.getCentreX();
                g.setColour (colours::line.withAlpha (0.35f));
                g.drawLine (x, (float) well.getY() + 4.0f, x, (float) well.getBottom() - 4.0f, 1.0f);
            }
        }

        //======================================================================
        // 50 seconds of short-term loudness with the -16..-14 delivery window
        // shaded across it. The integrated number says where the mix landed;
        // this says how it got there - whether the master sits at target or
        // averages there because a loud chorus is paying for a quiet verse.
        void drawHistory (juce::Graphics& g, juce::Rectangle<int> block) const
        {
            auto head = block.removeFromTop (13);
            g.setFont (monoFont (10.0f));
            g.setColour (colours::creamDim.withAlpha (0.75f));
            g.drawText ("SHORT-TERM LUFS", head, juce::Justification::centredLeft, false);
            g.drawText (juce::String (kHistorySeconds) + " S", head,
                        juce::Justification::centredRight, false);

            auto plot = block;
            if (plot.getHeight() < 14 || plot.getWidth() < 40)
                return;

            // Right-hand gutter carrying the two target values, so the shaded
            // band is self-labelling rather than a colour you have to know.
            const int gutter = plot.getWidth() >= 170 ? 32 : 0;
            auto axis = plot.removeFromRight (gutter);

            g.setColour (colours::slot);
            g.fillRect (plot);

            const auto lufsToY = [&] (float l)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f,
                                                (l - kTraceFloorLufs) / (kTraceCeilLufs - kTraceFloorLufs));
                return (float) plot.getBottom() - frac * (float) plot.getHeight();
            };

            const auto yApple   = lufsToY (kAppleTargetLufs);
            const auto ySpotify = lufsToY (kSpotifyTargetLufs);

            g.setColour (colours::cueTeal.withAlpha (0.15f));
            g.fillRect ((float) plot.getX(), ySpotify, (float) plot.getWidth(), yApple - ySpotify);

            // ---- the trace ------------------------------------------------
            // One column per pixel, coloured by which side of the delivery
            // window it fell on, with a bright cap so the contour still reads
            // as a line over the fill.
            const auto w = plot.getWidth();
            for (int k = 0; k < w; ++k)
            {
                // Newest sample at the right edge; the whole ring is stretched
                // over the whole width so the time axis does not change scale
                // as the buffer fills.
                const auto age = w > 1
                    ? juce::roundToInt ((float) (w - 1 - k) * (float) (kHistorySize - 1) / (float) (w - 1))
                    : 0;
                if (age >= historyFilled)
                    continue;

                const auto idx = (historyPos - 1 - age + 2 * kHistorySize) % kHistorySize;
                const auto v = history[(size_t) idx];
                if (v <= kInvalidLufs)
                    continue;

                const auto c = v > kSpotifyTargetLufs + kTargetToleranceLu ? colours::cueEmber
                             : v >= kAppleTargetLufs - kTargetToleranceLu  ? colours::cueTeal
                                                                           : colours::cueSky;
                const auto y = lufsToY (v);
                const auto x = (float) (plot.getX() + k);

                g.setColour (c.withAlpha (0.35f));
                g.fillRect (x, y, 1.0f, (float) plot.getBottom() - y);
                g.setColour (c);
                g.fillRect (x, y - 0.5f, 1.0f, 2.0f);
            }

            // ---- target lines and the integrated reading ------------------
            const float dashes[] = { 3.0f, 3.0f };
            g.setColour (colours::cueSky.withAlpha (0.7f));
            g.drawDashedLine ({ (float) plot.getX(), yApple, (float) plot.getRight(), yApple },
                              dashes, 2, 1.0f);
            g.setColour (colours::cueTeal.withAlpha (0.7f));
            g.drawDashedLine ({ (float) plot.getX(), ySpotify, (float) plot.getRight(), ySpotify },
                              dashes, 2, 1.0f);

            if (meters.lufsI > kInvalidLufs)
            {
                const auto yInt = lufsToY (meters.lufsI);
                g.setColour (colours::cueWhite.withAlpha (0.8f));
                g.drawLine ((float) plot.getX(), yInt, (float) plot.getRight(), yInt, 1.0f);
            }

            g.setColour (colours::line);
            g.drawRect (plot, 1);

            if (gutter > 0)
            {
                const auto tag = [&] (float lufs, float y, juce::Colour c)
                {
                    g.setColour (c);
                    g.drawText (juce::String ((int) lufs),
                                axis.getX() + 3, juce::roundToInt (y) - 6, axis.getWidth() - 3, 12,
                                juce::Justification::centredLeft, false);
                };

                g.setFont (monoFont (9.5f, true));
                tag (kSpotifyTargetLufs, ySpotify, colours::cueTeal);
                tag (kAppleTargetLufs,   yApple,   colours::cueSky);
            }
        }

        //======================================================================
        // The published requirement, stated rather than implied: each
        // platform's integrated target and true-peak ceiling, plus the gain it
        // would apply to the current integrated reading. Above the target a
        // master is turned down, not rejected - what it costs is dynamic
        // range, so the block reports the gain instead of pass/fail.
        void drawTargets (juce::Graphics& g, juce::Rectangle<int> block) const
        {
            g.setColour (colours::slot);
            g.fillRoundedRectangle (block.toFloat(), 2.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (block.toFloat().reduced (0.5f), 2.0f, 1.0f);

            auto inner = block.reduced (6, 4);
            if (inner.getWidth() < 60)
                return;

            auto head = inner.removeFromTop (13);
            g.setFont (monoFont (10.0f));
            g.setColour (colours::creamDim.withAlpha (0.8f));
            g.drawText ("STREAMING TARGET", head, juce::Justification::centredLeft, false);
            if (inner.getWidth() >= 250)
                g.drawText ("PLAYBACK GAIN", head, juce::Justification::centredRight, false);

            // Compact drops the ruler and keeps both platform rows: the ruler
            // is a picture of numbers that are printed right underneath it.
            if (! targetsCompact)
            {
                drawDeliveryRuler (g, inner.removeFromTop (13));
                inner.removeFromTop (3);
            }

            const auto rowH = juce::jlimit (14, 20, inner.getHeight() / 2);
            drawPlatformRow (g, inner.removeFromTop (rowH), "APPLE MUSIC", "APPLE",
                             kAppleTargetLufs, colours::cueSky);
            drawPlatformRow (g, inner.removeFromTop (rowH), "SPOTIFY", "SPTFY",
                             kSpotifyTargetLufs, colours::cueTeal);
        }

        // Horizontal -20..-10 LUFS scale carrying both platform targets and a
        // marker for the current integrated reading, so the delivery decision
        // is a glance rather than arithmetic.
        void drawDeliveryRuler (juce::Graphics& g, juce::Rectangle<int> rect) const
        {
            if (rect.getHeight() < 6 || rect.getWidth() < 40)
                return;

            const auto lufsToX = [&] (float lufs)
            {
                const auto frac = juce::jlimit (0.0f, 1.0f,
                                                (lufs - kRulerMinLufs) / (kRulerMaxLufs - kRulerMinLufs));
                return (float) rect.getX() + frac * (float) rect.getWidth();
            };

            g.setColour (colours::bg);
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
                g.fillRect (x - 1.0f, (float) rect.getY(), 2.0f, (float) rect.getHeight());
            };

            tick (kAppleTargetLufs,   colours::cueSky);
            tick (kSpotifyTargetLufs, colours::cueTeal);

            // Range ends, so the ruler is a scale rather than an unlabelled bar.
            g.setFont (monoFont (9.0f));
            g.setColour (colours::creamDim.withAlpha (0.7f));
            g.drawText (juce::String ((int) kRulerMinLufs), rect.getX() + 3, rect.getY(),
                        26, rect.getHeight(), juce::Justification::centredLeft, false);
            g.drawText (juce::String ((int) kRulerMaxLufs), rect.getRight() - 29, rect.getY(),
                        26, rect.getHeight(), juce::Justification::centredRight, false);

            if (meters.lufsI > kInvalidLufs)
            {
                const auto x = juce::jlimit ((float) rect.getX() + 1.0f,
                                             (float) rect.getRight() - 1.0f, lufsToX (meters.lufsI));
                g.setColour (colours::cueWhite);
                g.fillRect (x - 1.0f, (float) rect.getY() - 2.0f, 2.0f, (float) rect.getHeight() + 4.0f);
            }
        }

        // "APPLE MUSIC   -16 LUFS  -1 dBTP        -2.6 DB"
        void drawPlatformRow (juce::Graphics& g, juce::Rectangle<int> cell,
                              const juce::String& name, const juce::String& shortName,
                              float targetLufs, juce::Colour swatch) const
        {
            g.setColour (swatch);
            g.fillRect (cell.getX(), cell.getCentreY() - 4, 4, 8);
            cell.removeFromLeft (9);

            const auto wide = cell.getWidth();
            const bool longName = wide >= 230;
            const bool showCeiling = wide >= 300;
            const int nameW = longName ? juce::jlimit (56, 90, wide / 3) : juce::jmax (40, wide / 3);

            g.setFont (monoFont (11.0f));
            g.setColour (colours::cream.withAlpha (0.92f));
            g.drawText (longName ? name : shortName, cell.removeFromLeft (nameW),
                        juce::Justification::centredLeft, false);

            const auto v = verdict (targetLufs);
            g.setFont (monoFont (11.5f, true));
            g.setColour (v.second);
            g.drawText (v.first, cell.removeFromRight (juce::jmin (78, cell.getWidth())),
                        juce::Justification::centredRight, false);

            // The published requirement itself. It is the first thing to go
            // when the row runs out of room, but only after the name has
            // already been shortened for it.
            if (cell.getWidth() >= 52)
            {
                juce::String spec (juce::String ((int) targetLufs) + " LUFS");
                if (showCeiling)
                    spec += "  " + juce::String ((int) kTruePeakCeilingDbtp) + " dBTP";

                g.setFont (monoFont (10.0f));
                g.setColour (colours::creamDim.withAlpha (0.9f));
                g.drawText (spec, cell, juce::Justification::centredLeft, false);
            }
        }

        // The gain the platform's normalisation would apply to reach its
        // target. Negative means the release is played back quieter than it
        // was mastered. Both platforms let the listener switch normalisation
        // off, so this is what happens by default, not a guarantee.
        std::pair<juce::String, juce::Colour> verdict (float targetLufs) const
        {
            if (meters.lufsI <= kInvalidLufs)
                return { "--", colours::creamDim };

            const auto d = meters.lufsI - targetLufs;      // + = louder than target

            if (std::abs (d) <= kTargetToleranceLu)
                return { "ON TARGET", colours::cueTeal };

            if (d > 0.0f)
                return { "-" + juce::String (d, 1) + " DB", colours::cueEmber };

            return { "+" + juce::String (-d, 1) + " DB", colours::cueSand };
        }

        //======================================================================
        void drawCorrelation (juce::Graphics& g, juce::Rectangle<int> block) const
        {
            const int captionW = juce::jlimit (36, 50, block.getWidth() / 6);
            const int valueW   = block.getWidth() >= 150 ? 48 : 0;

            g.setFont (monoFont (10.0f));
            g.setColour (colours::creamDim.withAlpha (0.75f));
            g.drawText ("CORR", block.removeFromLeft (captionW), juce::Justification::centredLeft, false);

            const auto corr = juce::jlimit (-1.0f, 1.0f, meters.correlation);

            if (valueW > 0)
            {
                g.setFont (monoFont (12.0f, true));
                g.setColour (corr < 0.0f ? colours::cueEmber : colours::cream);
                g.drawText ((corr >= 0.0f ? "+" : "") + juce::String (corr, 2),
                            block.removeFromRight (valueW), juce::Justification::centredRight, false);
                block.removeFromRight (4);
            }

            auto bar = block.withSizeKeepingCentre (block.getWidth(), juce::jmin (13, block.getHeight()));
            if (bar.getWidth() < 30)
                return;

            g.setColour (colours::slot);
            g.fillRect (bar);

            const auto midX = (float) bar.getCentreX();
            const auto cw   = (float) bar.getWidth() * 0.5f * corr;
            g.setColour (corr >= 0.0f ? colours::cueTeal : colours::cueEmber);
            if (cw >= 0.0f)
                g.fillRect (midX, (float) bar.getY() + 1.0f, cw, (float) bar.getHeight() - 2.0f);
            else
                g.fillRect (midX + cw, (float) bar.getY() + 1.0f, -cw, (float) bar.getHeight() - 2.0f);

            // Quarter marks give the bar a scale; the centre notch is the one
            // that matters - mono content sits there, and drifting left of it
            // is the phase problem the meter exists to catch.
            g.setColour (colours::line);
            for (auto f : { 0.25f, 0.75f })
            {
                const auto x = (float) bar.getX() + f * (float) bar.getWidth();
                g.drawLine (x, (float) bar.getY() + 2.0f, x, (float) bar.getBottom() - 2.0f, 1.0f);
            }

            g.setColour (colours::creamDim.withAlpha (0.7f));
            g.drawLine (midX, (float) bar.getY(), midX, (float) bar.getBottom(), 1.0f);

            g.setColour (colours::line);
            g.drawRect (bar, 1);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterPanel)
    };
}
