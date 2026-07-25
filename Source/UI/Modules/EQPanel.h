#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"

#include <array>

namespace cue
{
    // Ten fixed octave bands presented like a compact console graphic EQ.
    // Every fader is APVTS-bound; range tinting is purely message-thread UI.
    class EQPanel final : public ModulePanel
    {
    public:
        explicit EQPanel (juce::AudioProcessorValueTreeState& state)
            : ModulePanel (state, "GRAPHIC EQ", pid::eqOn, colours::cueBlue)
        {
            // The board gives EQ a wide span; keep the shared floating-card
            // shell and spend that width on the ten continuous bands.
            setRackHardwareVisible (false);
            setDarkCardChrome (true);
            applyBandColours();

            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                const auto frequency = graphic_eq::frequencyLabels[(size_t) band];
                const auto range = band < 3 ? "LOW / SWELL"
                                 : band < 5 ? "LOW-MID / BODY"
                                 : band < 8 ? "MID-HIGH / EDGE"
                                            : "HIGH / SHIMMER";
                faders[(size_t) band]->setTooltip (
                    juce::String (frequency) + " Hz  |  " + range + "  |  Double-click: 0 dB");
                faders[(size_t) band]->getProperties().set ("cueGraphicEqFader", true);
            }
        }

        void refreshColours() override
        {
            ModulePanel::refreshColours();
            applyBandColours();
            repaint();
        }

    private:
        juce::Slider& gain31  { addFader (graphic_eq::gain31Id,  "", " dB") };
        juce::Slider& gain63  { addFader (graphic_eq::gain63Id,  "", " dB") };
        juce::Slider& gain125 { addFader (graphic_eq::gain125Id, "", " dB") };
        juce::Slider& gain250 { addFader (graphic_eq::gain250Id, "", " dB") };
        juce::Slider& gain500 { addFader (graphic_eq::gain500Id, "", " dB") };
        juce::Slider& gain1k  { addFader (graphic_eq::gain1kId,  "", " dB") };
        juce::Slider& gain2k  { addFader (graphic_eq::gain2kId,  "", " dB") };
        juce::Slider& gain4k  { addFader (graphic_eq::gain4kId,  "", " dB") };
        juce::Slider& gain8k  { addFader (graphic_eq::gain8kId,  "", " dB") };
        juce::Slider& gain16k { addFader (graphic_eq::gain16kId, "", " dB") };

        std::array<juce::Slider*, graphic_eq::bandCount> faders
        {
            &gain31, &gain63, &gain125, &gain250, &gain500,
            &gain1k, &gain2k, &gain4k, &gain8k, &gain16k
        };

        std::array<juce::Rectangle<int>, graphic_eq::bandCount> bandCells {};
        std::array<juce::Rectangle<int>, 4> groupRects {};
        juce::Rectangle<int> scaleRect;
        juce::Rectangle<int> faderRect;

        static juce::Colour primaryInk()   { return juce::Colour (0xfff4f7fb); }
        static juce::Colour secondaryInk() { return juce::Colour (0xff9aa7b8); }

        static juce::Colour colourForBand (int band)
        {
            if (band < 3) return colours::cueRed;
            if (band < 5) return colours::cueYellow;
            if (band < 8) return colours::cueBlue;
            return colours::cueCyan;
        }

        void applyBandColours()
        {
            for (int band = 0; band < graphic_eq::bandCount; ++band)
                faders[(size_t) band]->setColour (juce::Slider::thumbColourId,
                                                  colourForBand (band));
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            if (area.isEmpty())
            {
                for (auto* fader : faders)
                    fader->setBounds (juce::Rectangle<int>());
                for (auto& cell : bandCells)
                    cell = {};
                for (auto& rect : groupRects)
                    rect = {};
                scaleRect = {};
                faderRect = {};
                return;
            }

            // Prevent an ultra-wide host window from stretching ten faders
            // into ten unrelated islands. The card can grow with the board,
            // while the working deck remains a cohesive console strip.
            auto deck = area;
            if (deck.getWidth() > 1200)
                deck = deck.withSizeKeepingCentre (1200, deck.getHeight());

            scaleRect = deck.removeFromLeft (36);
            auto bandsArea = deck;
            auto headerRow = bandsArea.removeFromTop (15);
            auto frequencyRow = bandsArea.removeFromBottom (18);
            faderRect = bandsArea.reduced (0, 1);

            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                const auto left = deck.getX() + deck.getWidth() * band / graphic_eq::bandCount;
                const auto right = deck.getX() + deck.getWidth() * (band + 1) / graphic_eq::bandCount;
                bandCells[(size_t) band] = { left, headerRow.getY(), right - left,
                                             frequencyRow.getBottom() - headerRow.getY() };

                const juce::Rectangle<int> sliderCell (left, faderRect.getY(),
                                                       right - left, faderRect.getHeight());
                faders[(size_t) band]->setBounds (sliderCell.reduced (4, 0));
            }

            const auto groupRect = [this] (int first, int last)
            {
                return bandCells[(size_t) first]
                    .getUnion (bandCells[(size_t) last])
                    .reduced (2, 0);
            };
            groupRects[0] = groupRect (0, 2);
            groupRects[1] = groupRect (3, 4);
            groupRects[2] = groupRect (5, 7);
            groupRects[3] = groupRect (8, 9);
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (faderRect.isEmpty())
                return;

            static constexpr const char* groupNames[]
            {
                "LOW", "LOW MID", "PRESENCE", "AIR"
            };
            static constexpr int firstBands[] { 0, 3, 5, 8 };

            for (int group = 0; group < 4; ++group)
            {
                const auto colour = colourForBand (firstBands[group]);
                const auto rect = groupRects[(size_t) group].toFloat();
                g.setColour (colour.withAlpha (isLight() ? 0.065f : 0.105f));
                g.fillRoundedRectangle (rect, 4.0f);
                g.setColour (colour.withAlpha (isLight() ? 0.28f : 0.36f));
                g.drawRoundedRectangle (rect, 4.0f, 0.9f);

                g.setColour (colour.brighter (0.25f));
                g.setFont (uiFont (8.8f, true));
                auto groupHeader = groupRects[(size_t) group];
                g.drawText (groupNames[group], groupHeader.removeFromTop (15),
                            juce::Justification::centred, false);
            }

            // Shared scale and a stronger unity line keep ten faders readable
            // without repeating labels in every narrow band.
            g.setColour (primaryInk().withAlpha (0.28f));
            g.drawHorizontalLine (faderRect.getCentreY(),
                                  (float) faderRect.getX(), (float) faderRect.getRight());

            g.setFont (monoFont (8.4f, true));
            const auto drawScale = [&] (const juce::String& text, int centreY, bool unity)
            {
                g.setColour ((unity ? primaryInk() : secondaryInk())
                                 .withAlpha (unity ? 0.90f : 0.70f));
                g.drawText (text, scaleRect.withY (centreY - 7).withHeight (14),
                            juce::Justification::centredRight, false);
            };
            drawScale ("+12", faderRect.getY() + 3, false);
            drawScale ("0", faderRect.getCentreY(), true);
            drawScale ("-12", faderRect.getBottom() - 3, false);

            for (int band = 0; band < graphic_eq::bandCount; ++band)
            {
                auto cell = bandCells[(size_t) band];
                auto label = cell.removeFromBottom (18);
                g.setColour (colourForBand (band).brighter (0.25f).withAlpha (0.96f));
                g.setFont (monoFont (9.2f, true));
                g.drawText (graphic_eq::frequencyLabels[(size_t) band], label,
                            juce::Justification::centred, false);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EQPanel)
    };
}
