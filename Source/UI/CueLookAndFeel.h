#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// ============================================================================
// CUE RACK visual language: floating black-glass cards, raised titanium
// controls, native system typography, and high-contrast signal accents.
// ============================================================================

namespace cue
{
    // Two-theme palette. The FOUNDATION colours (backdrop, plates, wells,
    // outlines, ink) are swapped at runtime by applyTheme(); the PRIMARY
    // accents are theme-invariant so each module keeps its identity in both
    // looks. `dark` is the contrasting mark
    // drawn on accent-filled controls (knob pointers, toggle dots) and stays
    // dark in both themes because accents are mid-to-light tones.
    enum class Theme { dark, light };

    namespace colours
    {
        // ---- foundation (mutable; set by applyTheme) ------------------------
        inline juce::Colour bg       { 0xff0b0f17 };   // behind panels
        inline juce::Colour panel    { 0xff141b26 };   // module plate
        inline juce::Colour panelHi  { 0xff1d2736 };   // selected details
        inline juce::Colour slot     { 0xff080c12 };   // fader slots, wells
        inline juce::Colour line     { 0xff354154 };   // outlines
        inline juce::Colour cream    { 0xfff7f8fa };   // controls / text (ink)
        inline juce::Colour creamDim { 0xff98a3b5 };   // secondary text
        inline juce::Colour dark     { 0xff071019 };   // marks on accent chips

        // ---- CUE flat primary set -----------------------------------------
        inline const juce::Colour cueOrange  { 0xffff6900 };  // wordmark / selected trim
        inline const juce::Colour cueBlue    { 0xff4387ff };  // brand / input
        inline const juce::Colour cueTubeBlue { 0xff168fc4 }; // compressor hardware
        inline const juce::Colour cueRed     { 0xffff4d4d };  // dynamics / danger
        inline const juce::Colour cueYellow  { 0xfff5e500 };  // tone / finish
        inline const juce::Colour cueGreen   { 0xff26c86f };  // space / atmosphere
        inline const juce::Colour cueCyan    { 0xff22c7e8 };  // motion / width
        inline const juce::Colour cuePurple  { 0xff9b72ff };  // delay / modulation
        inline const juce::Colour cueMagenta { 0xfff052c8 };  // texture / crusher
        inline const juce::Colour cueWhite   { 0xfff7f8fa };  // master / output
    }

    // Current theme + the swap. applyTheme() reassigns the foundation colours;
    // callers must then repaint (and refresh any widget that cached a colour —
    // see CueLookAndFeel::refreshColours / ModulePanel::refreshColours).
    inline Theme currentTheme = Theme::dark;
    inline bool  isLight() { return currentTheme == Theme::light; }

    inline void applyTheme (Theme t)
    {
        currentTheme = t;

        if (t == Theme::light)
        {
            // Light Ambient Canvas Board (Ref Image 2):
            // Soft neutral ambient backdrop; pitch-black squircle cards float over it with deep shadows
            colours::bg       = juce::Colour (0xffdbe2ed);   // soft neutral ambient backdrop
            colours::panel    = juce::Colour (0xff0a0d14);   // glossy pitch-black squircle cards
            colours::panelHi  = juce::Colour (0xff141824);   // card highlight details
            colours::slot     = juce::Colour (0xff05070a);   // recessed wells
            colours::line     = juce::Colour (0xff252e3d);   // subtle card outlines
            colours::cream    = juce::Colour (0xfff4f7fb);   // high-contrast neon text / ink
            colours::creamDim = juce::Colour (0xff9aa7b8);   // secondary ink
            colours::dark     = juce::Colour (0xff05070a);   // marks on accent chips
        }
        else
        {
            // Deep OLED Pitch Black Mode (Ref Image 1):
            // Pure pitch black background with glowing dark cards
            colours::bg       = juce::Colour (0xff000000);   // pitch-black OLED background
            colours::panel    = juce::Colour (0xff0c0f17);   // dark squircle card plate
            colours::panelHi  = juce::Colour (0xff171d2b);   // card detail
            colours::slot     = juce::Colour (0xff06080d);   // recessed wells
            colours::line     = juce::Colour (0xff273142);   // card outlines
            colours::cream    = juce::Colour (0xfff7f8fa);   // vibrant white/neon text
            colours::creamDim = juce::Colour (0xff98a3b5);   // secondary text
            colours::dark     = juce::Colour (0xff05070a);   // marks on accent chips
        }
    }

    // Accents stay vibrant neon across both light ambient and deep dark themes
    inline juce::Colour themedTitleColour (juce::Colour accent)
    {
        return accent;
    }

    // System UI font resolves to San Francisco on macOS and the native sans
    // serif on other hosts. Monospaced remains available for meter telemetry.
    juce::Font uiFont   (float height, bool bold = false);
    juce::Font monoFont (float height, bool bold = false);

    class CueLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        CueLookAndFeel();

        // Re-apply the default colours this LnF caches, after applyTheme().
        void refreshColours();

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

        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y,
                            int width, int height, bool isVertical,
                            int thumbStartPosition, int thumbSize,
                            bool isMouseOver, bool isMouseDown) override;
        juce::Font getPopupMenuFont() override;
    };
}
