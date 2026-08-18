#include "ModulePanel.h"

#include <cmath>

namespace cue
{

namespace
{
    float approachCardValue (float current, float target, float amount)
    {
        return current + (target - current) * juce::jlimit (0.0f, 1.0f, amount);
    }
}

//==============================================================================
void PowerButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    if (getWidth() <= 4 || getHeight() <= 4)
        return;

    const auto b  = getLocalBounds().toFloat();
    const auto c  = b.getCentre();
    const auto r  = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;
    const auto on = getToggleState();

    if (on)
    {
        g.setColour (onColour);
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    }

    const auto brightInk = useDarkCardInk ? juce::Colour (0xfff4f7fb) : colours::cream;
    const auto dimInk = useDarkCardInk ? juce::Colour (0xff9aa7b8) : colours::creamDim;
    const auto fg = on ? colours::dark : (highlighted ? brightInk : dimInk);

    // Power glyph: open arc + line through the gap
    juce::Path arc;
    const auto ar = r * 0.52f;
    arc.addCentredArc (c.x, c.y + 0.5f, ar, ar, 0.0f, 0.7f,
                       juce::MathConstants<float>::twoPi - 0.7f, true);
    g.setColour (fg);
    g.strokePath (arc, juce::PathStrokeType (1.6f));
    g.drawLine (c.x, c.y - r * 0.75f, c.x, c.y - r * 0.05f, 1.6f);

    if (! on)
    {
        g.setColour (fg.withAlpha (0.7f));
        g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.0f);
    }
}

//==============================================================================
void RemoveButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    if (getWidth() <= 4 || getHeight() <= 4)
        return;

    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const auto r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;

    const auto idleInk = useDarkCardInk ? juce::Colour (0xff9aa7b8) : colours::creamDim;
    const auto fg = highlighted ? colours::cueRed : idleInk.withAlpha (0.6f);
    g.setColour (fg);
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.0f);

    const auto k = r * 0.42f;
    g.drawLine (c.x - k, c.y - k, c.x + k, c.y + k, 1.4f);
    g.drawLine (c.x - k, c.y + k, c.x + k, c.y - k, 1.4f);
}

//==============================================================================
CardModeButton::CardModeButton() : juce::Button ("Card details")
{
    setClickingTogglesState (true);
    setWantsKeyboardFocus (true);
    setTooltip ("Show all controls");
}

void CardModeButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto pill = getLocalBounds().toFloat().reduced (0.5f);
    const auto expanded = getToggleState();
    const auto accent = expanded ? juce::Colour (0xff57b9ff) : juce::Colour (0xffa8b4c4);
    const auto top = down ? juce::Colour (0xff0a0e15) : juce::Colour (0xff202936);
    const auto bottom = down ? juce::Colour (0xff151b25) : juce::Colour (0xff090d14);

    juce::ColourGradient fill (top, pill.getCentreX(), pill.getY(),
                               bottom, pill.getCentreX(), pill.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    g.setColour (accent.withAlpha (highlighted || expanded ? 0.88f : 0.38f));
    g.drawRoundedRectangle (pill, pill.getHeight() * 0.5f, 1.0f);

    auto textArea = getLocalBounds().reduced (8, 0);
    textArea.removeFromRight (10);
    g.setFont (uiFont (8.0f, true));
    g.setColour ((expanded ? juce::Colours::white : juce::Colour (0xffa8b4c4))
                     .withAlpha (highlighted ? 1.0f : 0.86f));
    g.drawText (expanded ? "LESS" : "MORE", textArea,
                juce::Justification::centredLeft, false);

    const auto cx = (float) getWidth() - 10.0f;
    const auto cy = (float) getHeight() * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath (cx - 3.0f, cy + (expanded ? 1.5f : -1.5f));
    chevron.lineTo (cx, cy + (expanded ? -1.5f : 1.5f));
    chevron.lineTo (cx + 3.0f, cy + (expanded ? 1.5f : -1.5f));
    g.setColour (accent.withAlpha (0.92f));
    g.strokePath (chevron, juce::PathStrokeType (1.2f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

//==============================================================================
ModulePanel::ModulePanel (juce::AudioProcessorValueTreeState& state,
                          juce::String titleText, const char* powerParamID,
                          juce::Colour accentColour)
    : apvts (state), title (std::move (titleText)), accent (accentColour)
{
    power.onColour = accent;
    rackHardwareVisible = false;
    darkCardChrome = true;
    power.useDarkCardInk = true;
    removeButton.useDarkCardInk = true;

    if (powerParamID != nullptr)
    {
        addAndMakeVisible (power);
        power.onStateChange = [this] { repaint(); };     // dim/undim with the switch
        powerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                              apvts, powerParamID, power);
    }

    addAndMakeVisible (removeButton);
    removeButton.onClick = [this]
    {
        if (onRemoveRequested != nullptr)
            onRemoveRequested();
    };

    addChildComponent (detailsButton);
    detailsButton.onClick = [this]
    {
        detailsExpanded = detailsButton.getToggleState();
        detailsButton.setTooltip (detailsExpanded ? "Show essential controls"
                                                   : "Show all controls");
        if (! detailsExpanded)
            detailsButton.grabKeyboardFocus();
        cardDetailsChanged();
        repaint();
    };
}

//==============================================================================
void ModulePanel::refreshColours()
{
    // Foundation colours moved with the theme; re-apply everything this panel's
    // widgets cached at construction time. Accents are theme-invariant.
    for (auto& [label, bright] : themedLabels)
        if (label != nullptr)
            label->setColour (juce::Label::textColourId,
                              darkCardChrome
                                  ? (bright ? juce::Colour (0xfff4f7fb)
                                            : juce::Colour (0xff9aa7b8))
                                  : (bright ? colours::cream : colours::creamDim));

    power.onColour = accent;
    for (auto& s : sliders)
        s->setColour (juce::Slider::thumbColourId, accent);
    for (auto& b : toggles)
        b->setColour (juce::ToggleButton::tickColourId, accent);

    repaint();
}

void ModulePanel::setRackInteractionLocked (bool shouldLock)
{
    rackInteractionLocked = shouldLock;
    draggingHeader = false;
    removeButton.setVisible (! shouldLock);
}

void ModulePanel::setDarkCardChrome (bool shouldUseDarkCardChrome)
{
    darkCardChrome = shouldUseDarkCardChrome;
    power.useDarkCardInk = shouldUseDarkCardChrome;
    removeButton.useDarkCardInk = shouldUseDarkCardChrome;
    repaint();
}

void ModulePanel::enableDetailsMode()
{
    detailsEnabled = true;
    detailsButton.setVisible (true);
    detailsButton.toFront (false);
    resized();
}

//==============================================================================
// Header strip = drag handle for reordering the rack
void ModulePanel::mouseDown (const juce::MouseEvent& e)
{
    if (! rackInteractionLocked && e.position.y < 34.0f && onDragStarted != nullptr)
    {
        draggingHeader = true;
        dragGrabOffset = e.getPosition();
        onDragStarted();
    }
}

void ModulePanel::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingHeader && onDragMoved != nullptr)
        onDragMoved (getPosition() + e.getPosition() - dragGrabOffset);
}

void ModulePanel::mouseUp (const juce::MouseEvent&)
{
    if (draggingHeader)
    {
        draggingHeader = false;
        if (onDragFinished != nullptr)
            onDragFinished();
    }
}

void ModulePanel::mouseEnter (const juce::MouseEvent& event)
{
    if (event.eventComponent != nullptr && event.eventComponent != this)
        event.eventComponent->repaint();
}

void ModulePanel::mouseExit (const juce::MouseEvent& event)
{
    if (event.eventComponent != nullptr && event.eventComponent != this)
        event.eventComponent->repaint();
}

void ModulePanel::tickCardAnimation (float rackLevel)
{
    if (! isShowing())
        return;

    const auto previousHover = cardHover;
    const auto previousPress = cardPress;
    const auto previousActivity = cardActivity;
    const auto previousDetails = detailsAmount;

    const auto hoverTarget = isMouseOver (true) ? 1.0f : 0.0f;
    const auto pressTarget = isMouseButtonDown (true) ? 1.0f : 0.0f;
    const auto activityTarget = isPowered()
        ? juce::jlimit (0.0f, 1.0f, std::sqrt (juce::jmax (0.0f, rackLevel)))
        : 0.0f;

    cardHover = approachCardValue (cardHover, hoverTarget, 0.24f);
    cardPress = approachCardValue (cardPress, pressTarget, 0.34f);
    cardActivity = approachCardValue (cardActivity, activityTarget,
                                      activityTarget > cardActivity ? 0.28f : 0.10f);
    if (detailsEnabled)
        detailsAmount = approachCardValue (detailsAmount, detailsExpanded ? 1.0f : 0.0f,
                                           detailsExpanded ? 0.20f : 0.27f);

    if (std::abs (cardHover - hoverTarget) < 0.002f) cardHover = hoverTarget;
    if (std::abs (cardPress - pressTarget) < 0.002f) cardPress = pressTarget;
    if (std::abs (cardActivity - activityTarget) < 0.003f) cardActivity = activityTarget;
    if (std::abs (detailsAmount - (detailsExpanded ? 1.0f : 0.0f)) < 0.002f)
        detailsAmount = detailsExpanded ? 1.0f : 0.0f;

    const auto elevationChanged = ! juce::approximatelyEqual (previousHover, cardHover)
                                  || ! juce::approximatelyEqual (previousPress, cardPress);
    const auto activityChanged = std::abs (previousActivity - cardActivity) > 0.012f;
    const auto detailsChanged = ! juce::approximatelyEqual (previousDetails, detailsAmount);
    if (detailsChanged)
    {
        layoutContent (contentArea());
        cardDetailsChanged();
    }
    if (elevationChanged || detailsChanged)
        repaint();
    else if (activityChanged)
        repaint (juce::Rectangle<int> (0, 0, getWidth(), juce::jmin (48, getHeight())));
}

juce::Rectangle<int> ModulePanel::contentArea() const
{
    auto r = getLocalBounds().reduced (12, 10);
    r.removeFromTop (34);
    if (tagline.isNotEmpty())
        r.removeFromBottom (16);
    return r;
}

void ModulePanel::resized()
{
    removeButton.setBounds (getWidth() - 34, 11, 18, 18);
    power.setBounds (getWidth() - 58, 11, 18, 18);
    detailsButton.setBounds (juce::jmax (0, getWidth() - 132), 10, 56, 20);
    if (detailsEnabled)
        detailsButton.toFront (false);
    layoutContent (contentArea());
}

void ModulePanel::parentHierarchyChanged()
{
    // Value popups must live INSIDE the editor. With a null parent JUCE puts
    // the bubble in its own native OS window, which is created on every drag
    // start — a visible hitch per knob grab on macOS.
    if (auto* top = getTopLevelComponent(); top != nullptr && top != this)
        for (auto& s : sliders)
            s->setPopupDisplayEnabled (true, false, top);
}

void ModulePanel::paint (juce::Graphics& g)
{
    if (getWidth() < 4 || getHeight() < 4)
        return;

    auto b = getLocalBounds().toFloat();

    paintPanelSurface (g, b);

    if (rackHardwareVisible)
    {
        drawScrew (g, 9.0f, 9.0f);
        drawScrew (g, b.getWidth() - 9.0f, 9.0f);
        drawScrew (g, 9.0f, b.getHeight() - 9.0f);
        drawScrew (g, b.getWidth() - 9.0f, b.getHeight() - 9.0f);
    }

    g.setColour (darkCardChrome ? accent.brighter (0.28f)
                                : themedTitleColour (accent));
    
    // Apple Watch / Live Activity style pill header badge
    const auto titleX = 14.0f;
    const auto titleY = 7.0f;
    const auto titleW = (float) juce::jmax (0, getWidth() - (detailsEnabled ? 164 : 92));
    const auto titleH = 22.0f;
    const auto pillW = juce::jmin (titleW, 145.0f);
    juce::Rectangle<float> titlePill (titleX, titleY, pillW, titleH);

    // Pill background capsule
    g.setColour (juce::Colour (0xff05070a).withAlpha (0.65f));
    g.fillRoundedRectangle (titlePill, titleH * 0.5f);
    g.setColour (accent.withAlpha (isPowered() ? 0.38f : 0.14f));
    g.drawRoundedRectangle (titlePill, titleH * 0.5f, 1.0f);

    // Glowing neon dot indicator
    const auto dotX = titleX + 11.0f;
    const auto dotY = titleY + titleH * 0.5f;
    if (isPowered())
    {
        g.setColour (accent.withAlpha (0.35f));
        g.fillEllipse (dotX - 5.0f, dotY - 5.0f, 10.0f, 10.0f);
    }
    g.setColour (isPowered() ? accent : colours::creamDim.withAlpha (0.4f));
    g.fillEllipse (dotX - 2.5f, dotY - 2.5f, 5.0f, 5.0f);

    // Badge text
    g.setColour (isPowered() ? colours::cream : colours::creamDim.withAlpha (0.6f));
    g.setFont (uiFont (10.5f, true));
    g.drawText (title.toUpperCase(), (int) (titleX + 22.0f), (int) titleY,
                (int) (titlePill.getWidth() - 26.0f), (int) titleH,
                juce::Justification::centredLeft, false);

    if (tagline.isNotEmpty())
    {
        g.setColour ((darkCardChrome ? juce::Colour (0xff9aa7b8) : colours::creamDim)
                         .withAlpha (0.75f));
        g.setFont (uiFont (9.0f));
        g.drawFittedText (tagline.toUpperCase(), 12, getHeight() - 22,
                          juce::jmax (0, getWidth() - 24), 14, juce::Justification::centredLeft, 2);
    }

    paintContent (g, contentArea());
}

void ModulePanel::paintPanelSurface (juce::Graphics& g, juce::Rectangle<float> b)
{
    if (b.getWidth() < 20.0f || b.getHeight() < 20.0f)
        return;

    const auto surface = b.reduced (5.5f, 4.5f).withTrimmedBottom (2.0f);
    const auto radius = 22.0f; // Apple squircle continuous corner radius
    const auto elevation = cardHover * (1.0f - cardPress * 0.45f)
                           + (draggingHeader ? 0.85f : 0.0f);

    // Multi-stage soft drop shadow for floating elevation on Light/Dark canvas
    const auto shadowAlphaBase = isLight() ? 0.22f : 0.16f;

    // Wide ambient soft shadow
    g.setColour (juce::Colours::black.withAlpha (shadowAlphaBase + elevation * 0.08f));
    g.fillRoundedRectangle (surface.expanded (2.5f).translated (0.0f, 5.0f + elevation * 4.5f),
                            radius + 3.0f);

    // Mid contact shadow
    g.setColour (juce::Colours::black.withAlpha ((shadowAlphaBase + 0.10f) + elevation * 0.06f));
    g.fillRoundedRectangle (surface.expanded (1.0f).translated (0.0f, 2.5f + elevation * 2.0f),
                            radius + 1.0f);

    // Deep pitch-black / titanium card body
    juce::ColourGradient titanium (juce::Colour (0xff171c26),
                                   surface.getCentreX(), surface.getY(),
                                   juce::Colour (0xff06090e),
                                   surface.getCentreX(), surface.getBottom(), false);
    titanium.addColour (0.35, juce::Colour (0xff0f141e));
    titanium.addColour (0.75, juce::Colour (0xff090c12));
    g.setGradientFill (titanium);
    g.fillRoundedRectangle (surface, radius);

    // Corner accent wash glow
    const auto glowAlpha = 0.08f + cardHover * 0.09f + cardActivity * 0.07f;
    juce::ColourGradient accentWash (accent.withAlpha (glowAlpha),
                                     surface.getRight() - surface.getWidth() * 0.15f,
                                     surface.getY() + surface.getHeight() * 0.15f,
                                     accent.withAlpha (0.0f),
                                     surface.getRight() - surface.getWidth() * 0.65f,
                                     surface.getY() + surface.getHeight() * 0.75f, true);
    g.setGradientFill (accentWash);
    g.fillRoundedRectangle (surface, radius);

    // Top rim specular highlight sheen (glossy Apple hardware top edge)
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.16f + cardHover * 0.08f),
                                surface.getCentreX(), surface.getY(),
                                juce::Colours::white.withAlpha (0.0f),
                                surface.getCentreX(), surface.getY() + surface.getHeight() * 0.38f,
                                false);
    g.setGradientFill (sheen);
    g.fillRoundedRectangle (surface.reduced (1.0f), radius - 1.0f);

    // Outline stroke
    g.setColour (juce::Colours::white.withAlpha (0.13f + cardHover * 0.07f));
    g.drawRoundedRectangle (surface.reduced (0.5f), radius, 1.0f);

    // Top specular arc highlight
    g.setColour (accent.withAlpha (0.42f + cardHover * 0.32f + cardActivity * 0.20f));
    g.drawLine (surface.getX() + radius, surface.getY() + 1.0f,
                surface.getRight() - radius, surface.getY() + 1.0f, 1.4f);
}

void ModulePanel::paintOverChildren (juce::Graphics& g)
{
    if (getWidth() < 4 || getHeight() < 4)
        return;

    // Module off: dim everything below the header. The header (title, power,
    // remove) stays bright so re-enabling is obvious.
    if (! isPowered() && getHeight() > 40)
    {
        const auto dimArea = darkCardChrome
            ? getLocalBounds().toFloat().reduced (6.0f, 5.0f).withTrimmedTop (29.0f)
            : getLocalBounds().toFloat().reduced (1.0f).withTrimmedTop (34.0f);
        g.setColour ((darkCardChrome ? juce::Colour (0xff05080d) : colours::slot)
                         .withAlpha (0.70f));
        g.fillRoundedRectangle (dimArea, darkCardChrome ? 10.0f : 3.0f);
    }
}

//==============================================================================
juce::Slider& ModulePanel::makeSlider (const char* paramID, const juce::String& labelText,
                                       juce::Slider::SliderStyle style)
{
    auto slider = std::make_unique<juce::Slider> (style, juce::Slider::NoTextBox);
    slider->setName (labelText);
    slider->setPopupDisplayEnabled (true, false, nullptr);
    slider->setMouseDragSensitivity (140);
    // The rack owns vertical wheel gestures. Disabling Slider's built-in
    // wheel editing lets JUCE pass the event up to the containing Viewport,
    // so scrolling over a control cannot accidentally automate a parameter.
    slider->setScrollWheelEnabled (false);
    slider->setColour (juce::Slider::thumbColourId, accent);
    slider->addMouseListener (this, false);
    addAndMakeVisible (*slider);

    auto label = std::make_unique<juce::Label> (juce::String(), labelText.toUpperCase());
    label->setFont (uiFont (10.5f));
    label->setColour (juce::Label::textColourId, juce::Colour (0xff9aa7b8));
    label->setJustificationType (juce::Justification::centred);
    label->setInterceptsMouseClicks (false, false);
    addAndMakeVisible (*label);

    sliderAttachments.push_back (
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, paramID, *slider));

    if (auto* p = apvts.getParameter (paramID))
        slider->setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));

    labelFor[slider.get()] = label.get();
    themedLabels.push_back ({ label.get(), false });   // dim, follows theme
    ownedLabels.push_back (std::move (label));
    sliders.push_back (std::move (slider));
    return *sliders.back();
}

juce::Slider& ModulePanel::addKnob (const char* paramID, const juce::String& labelText,
                                    const juce::String& suffix, int decimals)
{
    auto& s = makeSlider (paramID, labelText, juce::Slider::RotaryHorizontalVerticalDrag);
    s.textFromValueFunction = [suffix, decimals] (double v)
    {
        return juce::String (v, decimals) + suffix;
    };
    return s;
}

juce::Slider& ModulePanel::addChoiceKnob (const char* paramID, const juce::String& labelText,
                                          const juce::StringArray& names, const juce::String& suffix)
{
    auto& s = makeSlider (paramID, labelText, juce::Slider::RotaryHorizontalVerticalDrag);
    s.textFromValueFunction = [names, suffix] (double v)
    {
        const auto i = juce::jlimit (0, names.size() - 1, (int) std::lround (v));
        return names[i] + suffix;
    };
    return s;
}

juce::Slider& ModulePanel::addFader (const char* paramID, const juce::String& labelText,
                                     const juce::String& suffix)
{
    auto& s = makeSlider (paramID, labelText, juce::Slider::LinearVertical);
    s.textFromValueFunction = [suffix] (double v)
    {
        return juce::String (v, 1) + suffix;
    };
    return s;
}

juce::Slider& ModulePanel::addChoiceFader (const char* paramID, const juce::String& labelText,
                                           const juce::StringArray& names, const juce::String& suffix)
{
    auto& s = makeSlider (paramID, labelText, juce::Slider::LinearVertical);
    s.textFromValueFunction = [names, suffix] (double v)
    {
        const auto i = juce::jlimit (0, names.size() - 1, (int) std::lround (v));
        return names[i] + suffix;
    };
    return s;
}

juce::ToggleButton& ModulePanel::addToggle (const char* paramID, const juce::String& labelText)
{
    auto toggle = std::make_unique<juce::ToggleButton> (labelText);
    toggle->setName (labelText);
    toggle->getProperties().set ("cueDarkCard", true);
    toggle->setColour (juce::ToggleButton::tickColourId, accent);
    addAndMakeVisible (*toggle);
    buttonAttachments.push_back (
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            apvts, paramID, *toggle));
    toggles.push_back (std::move (toggle));
    return *toggles.back();
}

juce::Label& ModulePanel::addStatic (const juce::String& text, float fontHeight, bool bright)
{
    auto label = std::make_unique<juce::Label> (juce::String(), text.toUpperCase());
    label->setFont (uiFont (fontHeight, bright));
    label->setColour (juce::Label::textColourId,
                      bright ? juce::Colour (0xfff4f7fb) : juce::Colour (0xff9aa7b8));
    label->setJustificationType (juce::Justification::centred);
    label->setInterceptsMouseClicks (false, false);
    addAndMakeVisible (*label);
    themedLabels.push_back ({ label.get(), bright });
    ownedLabels.push_back (std::move (label));
    return *ownedLabels.back();
}

//==============================================================================
void ModulePanel::placeKnob (juce::Slider& s, juce::Rectangle<int> cell, int knobSize)
{
    // Knob + label move as one unit, label hugging the knob's bottom edge.
    constexpr int labelH = 15, gap = 1;
    const int k = juce::jmin (knobSize,
                              juce::jmax (20, juce::jmin (cell.getWidth() - 4,
                                                         cell.getHeight() - labelH - gap)));

    auto unit = cell.withSizeKeepingCentre (cell.getWidth(), k + gap + labelH);
    s.setBounds (unit.removeFromTop (k).withSizeKeepingCentre (k, k));
    unit.removeFromTop (gap);
    if (auto* l = labelFor[&s])
        l->setBounds (unit);
}

void ModulePanel::placeFader (juce::Slider& s, juce::Rectangle<int> cell)
{
    auto labelArea = cell.removeFromBottom (15);
    s.setBounds (cell.reduced (0, 1));
    if (auto* l = labelFor[&s])
        l->setBounds (labelArea);
}

void ModulePanel::placeFaderH (juce::Slider& s, juce::Rectangle<int> cell, int labelWidth)
{
    auto labelArea = cell.removeFromLeft (labelWidth);
    s.setBounds (cell.reduced (2, 0));
    if (auto* l = labelFor[&s])
    {
        l->setBounds (labelArea);
        l->setJustificationType (juce::Justification::centredLeft);
    }
}

void ModulePanel::setControlVisible (juce::Slider& slider, bool shouldBeVisible)
{
    slider.setVisible (shouldBeVisible);
    if (const auto it = labelFor.find (&slider); it != labelFor.end() && it->second != nullptr)
        it->second->setVisible (shouldBeVisible);
}

void ModulePanel::setControlAlpha (juce::Slider& slider, float alpha)
{
    alpha = juce::jlimit (0.0f, 1.0f, alpha);
    slider.setAlpha (alpha);
    if (const auto it = labelFor.find (&slider); it != labelFor.end() && it->second != nullptr)
        it->second->setAlpha (alpha);
}

void ModulePanel::setControlLabelColour (juce::Slider& slider, juce::Colour colour)
{
    if (const auto it = labelFor.find (&slider); it != labelFor.end() && it->second != nullptr)
        it->second->setColour (juce::Label::textColourId, colour);
}

void ModulePanel::setControlVisible (juce::ToggleButton& toggle, bool shouldBeVisible)
{
    toggle.setVisible (shouldBeVisible);
}

void ModulePanel::setControlAlpha (juce::ToggleButton& toggle, float alpha)
{
    toggle.setAlpha (juce::jlimit (0.0f, 1.0f, alpha));
}

//==============================================================================
void ModulePanel::drawDotGrid (juce::Graphics& g, juce::Rectangle<float> area,
                               int cols, int rows, float dotRadius, juce::Colour colour)
{
    g.setColour (colour);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
        {
            const auto x = area.getX() + (cols <= 1 ? 0.5f : (float) c / (float) (cols - 1)) * area.getWidth();
            const auto y = area.getY() + (rows <= 1 ? 0.5f : (float) r / (float) (rows - 1)) * area.getHeight();
            g.fillEllipse (x - dotRadius, y - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);
        }
}

void ModulePanel::drawJackRow (juce::Graphics& g, juce::Rectangle<float> area,
                               int count, const juce::String& caption)
{
    if (caption.isNotEmpty())
    {
        g.setColour (colours::creamDim);
        g.setFont (monoFont (8.5f));
        g.drawText ("[ " + caption.toUpperCase() + " ]", area.removeFromTop (10.0f),
                    juce::Justification::centred, false);
        area.removeFromTop (2.0f);
    }

    const float r = 5.0f;
    const auto cy = area.getCentreY();
    for (int i = 0; i < count; ++i)
    {
        const auto cx = area.getX() + ((float) i + 0.5f) / (float) count * area.getWidth();
        g.setColour (colours::slot);
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (colours::cream);
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.3f);
    }
}

void ModulePanel::drawScrew (juce::Graphics& g, float cx, float cy)
{
    const float r = 3.2f;
    g.setColour (colours::creamDim.withAlpha (0.65f));
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
    g.drawLine (cx - r * 0.6f, cy - r * 0.6f, cx + r * 0.6f, cy + r * 0.6f, 1.0f);
}

} // namespace cue
