#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// ============================================================================
// CUE RACK visual language: dark warm charcoal panels, cream controls,
// tiny uppercase monospaced labels, vintage modular/test-equipment feel.
// ============================================================================

namespace cue
{
    namespace colours
    {
        // Warm charcoal foundation
        inline const juce::Colour bg       { 0xff171412 };   // behind panels
        inline const juce::Colour panel    { 0xff242019 };   // module plate
        inline const juce::Colour panelHi  { 0xff2b261e };   // raised details
        inline const juce::Colour slot     { 0xff14100d };   // fader slots, wells
        inline const juce::Colour line     { 0xff4a4238 };   // outlines
        inline const juce::Colour cream    { 0xfff2e7da };   // controls / text (warm ivory)
        inline const juce::Colour creamDim { 0xff9c9082 };   // secondary text
        inline const juce::Colour dark     { 0xff171009 };   // marks on cream

        // CUE core ramp: deep signature orange -> warm white (the logo gradient)
        inline const juce::Colour cueOrange { 0xffd9542f };  // signature deep orange
        inline const juce::Colour cueEmber  { 0xffe2603a };
        inline const juce::Colour cueMid    { 0xffe88a55 };
        inline const juce::Colour cuePeach  { 0xffefa98c };
        inline const juce::Colour cueSand   { 0xfff3b27e };
        inline const juce::Colour cueBlush  { 0xfff0bfa0 };
        inline const juce::Colour cuePale   { 0xfff5c9a8 };
        inline const juce::Colour cueWhite  { 0xfff6e7d8 };  // warm white

        // Cool counterpoints for the space/time/width modules — the orb's
        // environment colours, complementing the warm core ramp
        inline const juce::Colour cueTeal   { 0xff7fc9b4 };  // reverb / atmosphere
        inline const juce::Colour cueViolet { 0xffa48fe0 };  // delay / echoes
        inline const juce::Colour cueSky    { 0xff85bdd8 };  // imager / stereo field
        inline const juce::Colour cueIce    { 0xffcfe3ea };  // halftime / frozen time
        inline const juce::Colour cueTube   { 0xffe8a04c };  // amp / tube glow
    }

    // Monospaced UI font (JUCE 7/8 compatible)
    juce::Font monoFont (float height, bool bold = false);

    class CueLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        CueLookAndFeel();

        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPosProportional, float rotaryStartAngle,
                               float rotaryEndAngle, juce::Slider&) override;

        void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPos, float minSliderPos, float maxSliderPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;

        void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

        juce::Font getSliderPopupFont (juce::Slider&) override;
        int getSliderPopupPlacement (juce::Slider&) override;
        void drawBubble (juce::Graphics&, juce::BubbleComponent&,
                         const juce::Point<float>& tip,
                         const juce::Rectangle<float>& body) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&,
                                   const juce::Colour& backgroundColour,
                                   bool shouldDrawButtonAsHighlighted,
                                   bool shouldDrawButtonAsDown) override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&,
                             bool shouldDrawButtonAsHighlighted,
                             bool shouldDrawButtonAsDown) override;
    };
}
