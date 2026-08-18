#include "CueLookAndFeel.h"

namespace cue
{

juce::Font uiFont (float height, bool bold)
{
    const auto style = bold ? juce::Font::bold : juce::Font::plain;
   #if JUCE_MAJOR_VERSION >= 8
    return juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), height, style));
   #else
    return juce::Font (juce::Font::getDefaultSansSerifFontName(), height, style);
   #endif
}

juce::Font monoFont (float height, bool bold)
{
    const auto style = bold ? juce::Font::bold : juce::Font::plain;
   #if JUCE_MAJOR_VERSION >= 8
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, style));
   #else
    return juce::Font (juce::Font::getDefaultMonospacedFontName(), height, style);
   #endif
}

CueLookAndFeel::CueLookAndFeel()
{
    refreshColours();
}

void CueLookAndFeel::refreshColours()
{
    setColour (juce::Slider::thumbColourId, colours::cream);   // knob/cap body; panels tint per-module
    setColour (juce::Slider::textBoxTextColourId, colours::cream);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, colours::creamDim);
    setColour (juce::BubbleComponent::backgroundColourId, colours::slot);
    setColour (juce::BubbleComponent::outlineColourId, colours::line);
    setColour (juce::TooltipWindow::textColourId, colours::cream);
    setColour (juce::ToggleButton::tickColourId, colours::cueBlue);
}

//==============================================================================
void CueLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                       float pos, float startAngle, float endAngle, juce::Slider& s)
{
    if (width <= 0 || height <= 0)
        return;

    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = bounds.getCentre();
    const auto radius = juce::jmax (2.0f,
        juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f);
    const auto angle = startAngle + pos * (endAngle - startAngle);
    const auto enabledAlpha = s.isEnabled() ? 1.0f : 0.36f;
    const auto accent = s.findColour (juce::Slider::thumbColourId);
    const auto focused = s.isMouseOverOrDragging();

    const auto trackRadius = radius - 2.0f;
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, trackRadius, trackRadius, 0.0f,
                         startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff05080d).withAlpha (0.92f * enabledAlpha));
    g.strokePath (track, juce::PathStrokeType (2.3f,
                                               juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    if (pos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, trackRadius, trackRadius, 0.0f,
                                startAngle, angle, true);
        g.setColour (accent.withAlpha ((focused ? 1.0f : 0.84f) * enabledAlpha));
        g.strokePath (valueArc, juce::PathStrokeType (2.3f,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    if (focused)
    {
        g.setColour (accent.withAlpha (0.13f * enabledAlpha));
        g.fillEllipse (centre.x - radius, centre.y - radius,
                       radius * 2.0f, radius * 2.0f);
    }

    const auto skirtRadius = radius - 5.4f;
    g.setColour (juce::Colours::black.withAlpha (0.58f * enabledAlpha));
    g.fillEllipse (centre.x - skirtRadius, centre.y - skirtRadius + 2.0f,
                   skirtRadius * 2.0f, skirtRadius * 2.0f);

    const auto capRadius = juce::jmax (2.0f, skirtRadius - 1.0f);
    juce::ColourGradient cap (juce::Colour (0xff667283).withAlpha (enabledAlpha),
                              centre.x - capRadius * 0.42f,
                              centre.y - capRadius * 0.48f,
                              juce::Colour (0xff111721).withAlpha (enabledAlpha),
                              centre.x + capRadius * 0.68f,
                              centre.y + capRadius * 0.72f, false);
    g.setGradientFill (cap);
    g.fillEllipse (centre.x - capRadius, centre.y - capRadius,
                   capRadius * 2.0f, capRadius * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.17f * enabledAlpha));
    g.drawEllipse (centre.x - capRadius + 0.5f, centre.y - capRadius + 0.5f,
                   capRadius * 2.0f - 1.0f, capRadius * 2.0f - 1.0f, 1.0f);

    const auto pointerStart = centre.getPointOnCircumference (capRadius * 0.18f, angle);
    const auto pointerEnd = centre.getPointOnCircumference (capRadius * 0.78f, angle);
    g.setColour (juce::Colours::white.withAlpha (0.94f * enabledAlpha));
    g.drawLine ({ pointerStart, pointerEnd }, juce::jmax (1.6f, capRadius * 0.11f));
    g.setColour (accent.withAlpha (0.96f * enabledAlpha));
    g.fillEllipse (centre.x - 1.5f, centre.y - 1.5f, 3.0f, 3.0f);
}

//==============================================================================
void CueLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, float, float,
                                       juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (width <= 0 || height <= 0)
        return;
    const auto enabled  = s.isEnabled();
    const auto body     = s.findColour (juce::Slider::thumbColourId);
    const auto cream    = enabled ? body : body.withAlpha (0.35f);
    const auto creamDim = enabled ? colours::creamDim : colours::creamDim.withAlpha (0.35f);

    if (style == juce::Slider::LinearVertical)
    {
        const auto cx = (float) x + (float) width * 0.5f;

        // Side tick marks
        g.setColour (creamDim.withAlpha (0.6f));
        const int nTicks = 7;
        for (int i = 0; i < nTicks; ++i)
        {
            const auto ty = (float) y + (float) i / (float) (nTicks - 1) * (float) (height - 1);
            g.drawLine (cx - 13.0f, ty, cx - 9.0f, ty, 1.0f);
            g.drawLine (cx + 9.0f,  ty, cx + 13.0f, ty, 1.0f);
        }

        // Slot
        g.setColour (colours::slot);
        g.fillRoundedRectangle (cx - 2.0f, (float) y, 4.0f, (float) height, 2.0f);
        g.setColour (colours::line);
        g.drawRoundedRectangle (cx - 2.0f, (float) y, 4.0f, (float) height, 2.0f, 1.0f);

        // Cap
        const auto capW = 20.0f, capH = 13.0f;
        juce::Rectangle<float> cap (cx - capW * 0.5f, sliderPos - capH * 0.5f, capW, capH);
        g.setColour (cream);
        g.fillRoundedRectangle (cap, 2.0f);
        g.setColour (colours::dark);
        g.drawRoundedRectangle (cap, 2.0f, 1.0f);
        g.drawLine (cap.getX() + 2.0f, cap.getCentreY(), cap.getRight() - 2.0f, cap.getCentreY(), 1.4f);
    }
    else // horizontal
    {
        const auto cy = (float) y + (float) height * 0.5f;

        g.setColour (colours::slot);
        g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) width, 4.0f, 2.0f);
        g.setColour (colours::line);
        g.drawRoundedRectangle ((float) x, cy - 2.0f, (float) width, 4.0f, 2.0f, 1.0f);

        const auto capW = 13.0f, capH = 20.0f;
        juce::Rectangle<float> cap (sliderPos - capW * 0.5f, cy - capH * 0.5f, capW, capH);
        g.setColour (cream);
        g.fillRoundedRectangle (cap, 2.0f);
        g.setColour (colours::dark);
        g.drawRoundedRectangle (cap, 2.0f, 1.0f);
        g.drawLine (cap.getCentreX(), cap.getY() + 2.0f, cap.getCentreX(), cap.getBottom() - 2.0f, 1.4f);
    }
}

//==============================================================================
void CueLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b,
                                       bool highlighted, bool)
{
    if (b.getWidth() <= 0 || b.getHeight() <= 0)
        return;
    const auto enabled = b.isEnabled();
    const auto on      = b.getToggleState();
    auto box = juce::Rectangle<float> (0.0f, ((float) b.getHeight() - 13.0f) * 0.5f, 13.0f, 13.0f);

    const auto darkCard = (bool) b.getProperties().getWithDefault ("cueDarkCard", false);
    const auto useDarkInk = (bool) b.getProperties().getWithDefault ("cueUseDarkInk", false);
    const auto primaryInk = useDarkInk ? colours::dark : colours::cream;
    const auto secondaryInk = useDarkInk ? colours::dark.withAlpha (0.68f) : colours::creamDim;
    auto cream = darkCard ? juce::Colour (0xfff4f7fb) : primaryInk;
    auto creamDim = darkCard ? juce::Colour (0xff9aa7b8) : secondaryInk;
    cream = enabled ? cream : cream.withAlpha (0.35f);
    creamDim = enabled ? creamDim : creamDim.withAlpha (0.35f);

    if (on)
    {
        auto chipColour = useDarkInk ? colours::dark
                                     : b.findColour (juce::ToggleButton::tickColourId);
        if (! enabled)
            chipColour = chipColour.withAlpha (0.35f);
        g.setColour (chipColour);
        g.fillRoundedRectangle (box, 2.5f);
        g.setColour (useDarkInk ? colours::cueWhite : colours::dark);
        g.fillEllipse (box.reduced (4.2f));
    }
    else
    {
        g.setColour (highlighted ? cream : creamDim);
        g.drawRoundedRectangle (box.reduced (0.6f), 2.5f, 1.2f);
    }

    if (b.getButtonText().isNotEmpty())
    {
        g.setColour (on ? cream : creamDim);
        const auto fontSize = (float) b.getProperties().getWithDefault ("cueToggleFontSize", 10.5);
        g.setFont (uiFont (fontSize, fontSize >= 11.0f));
        g.drawText (b.getButtonText().toUpperCase(),
                    b.getLocalBounds().withTrimmedLeft (19),
                    juce::Justification::centredLeft, false);
    }
}

//==============================================================================
juce::Font CueLookAndFeel::getSliderPopupFont (juce::Slider&)         { return uiFont (12.5f, true); }
int CueLookAndFeel::getSliderPopupPlacement (juce::Slider&)           { return juce::BubbleComponent::above; }

void CueLookAndFeel::drawBubble (juce::Graphics& g, juce::BubbleComponent& bubble,
                                 const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    if (body.getWidth() <= 0.0f || body.getHeight() <= 0.0f)
        return;
    g.setColour (bubble.findColour (juce::BubbleComponent::backgroundColourId));
    g.fillRoundedRectangle (body, 3.0f);
    g.setColour (bubble.findColour (juce::BubbleComponent::outlineColourId));
    g.drawRoundedRectangle (body, 3.0f, 1.0f);
}

//==============================================================================
void CueLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b,
                                           const juce::Colour& background, bool highlighted, bool down)
{
    if (b.getWidth() <= 1 || b.getHeight() <= 1)
        return;
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto base = background.isTransparent() ? colours::panel : background;
    const auto fill = down ? base.interpolatedWith (colours::slot, 0.34f)
                           : base.interpolatedWith (colours::panelHi, highlighted ? 0.40f : 0.14f);
    g.setColour (fill);
    const auto radius = juce::jmin (8.0f, r.getHeight() * 0.5f);
    g.fillRoundedRectangle (r, radius);
    g.setColour (highlighted ? colours::cream : colours::creamDim);
    g.drawRoundedRectangle (r, radius, 1.0f);
}

juce::Font CueLookAndFeel::getTextButtonFont (juce::TextButton&, int)   { return uiFont (10.5f, true); }

void CueLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b,
                                     bool highlighted, bool)
{
    if (b.getWidth() <= 0 || b.getHeight() <= 0)
        return;
    const auto colourId = b.getToggleState() ? juce::TextButton::textColourOnId
                                              : juce::TextButton::textColourOffId;
    const auto configuredInk = b.findColour (colourId);
    g.setColour (highlighted ? configuredInk.interpolatedWith (colours::cream, 0.42f)
                             : configuredInk);
    g.setFont (uiFont (10.5f, true));
    g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds(),
                juce::Justification::centred, false);
}

//==============================================================================
void CueLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y,
                                    int width, int height, bool isVertical,
                                    int thumbStart, int thumbSize,
                                    bool isMouseOver, bool isMouseDown)
{
    if (width <= 0 || height <= 0 || thumbSize <= 0)
        return;

    auto thumb = isVertical
        ? juce::Rectangle<float> ((float) x + (float) width * 0.28f,
                                  (float) thumbStart,
                                  (float) width * 0.44f,
                                  (float) thumbSize)
        : juce::Rectangle<float> ((float) thumbStart,
                                  (float) y + (float) height * 0.28f,
                                  (float) thumbSize,
                                  (float) height * 0.44f);

    const auto alpha = isMouseDown ? 0.72f : (isMouseOver ? 0.54f : 0.32f);
    const auto ink = isLight() ? juce::Colours::black : juce::Colours::white;
    g.setColour (ink.withAlpha (alpha));
    g.fillRoundedRectangle (thumb, juce::jmin (thumb.getWidth(), thumb.getHeight()) * 0.5f);
}

juce::Font CueLookAndFeel::getPopupMenuFont()
{
    return uiFont (13.0f);
}

} // namespace cue
