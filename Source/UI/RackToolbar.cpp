#include "RackToolbar.h"

namespace cue
{

//==============================================================================
// Chips
//==============================================================================
class RackToolbar::ModuleChip final : public juce::Component
{
public:
    ModuleChip (RackToolbar& t, juce::String moduleId, juce::Colour c)
        : toolbar (t), id (std::move (moduleId)), colour (c)
    {
        setRepaintsOnMouseActivity (true);
    }

    void tick()
    {
        const auto target = isMouseOverOrDragging() ? 1.0f : 0.0f;
        const auto next = hover + (target - hover) * 0.22f;
        if (std::abs (next - hover) > 0.001f)
        {
            hover = next;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (getWidth() <= 2 || getHeight() <= 2)
            return;

        const auto lift = hover * 1.5f;
        const auto r = getLocalBounds().toFloat().reduced (1.0f).translated (0.0f, -lift);
        const auto foreground = colour.interpolatedWith (juce::Colours::white, 0.12f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.42f + hover * 0.18f),
                          8 + juce::roundToInt (hover * 3.0f), { 0, 3 })
            .drawForRectangle (g, r.getSmallestIntegerContainer());
        juce::ColourGradient fill (juce::Colour (0xff252e3b).interpolatedWith (colour, 0.04f + hover * 0.10f),
                                   r.getX(), r.getY(),
                                   juce::Colour (0xff080b11).interpolatedWith (colour, 0.02f + hover * 0.05f),
                                   r.getX(), r.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (foreground.withAlpha (0.20f + hover * 0.62f));
        g.drawRoundedRectangle (r.reduced (0.5f), 13.5f, 1.0f);

        drawModuleIcon (g, id, { r.getX(), r.getY() + 4.0f, r.getWidth(), 34.0f },
                        toolbar.phase, foreground);

        g.setColour (juce::Colours::white.withAlpha (0.66f + hover * 0.34f));
        g.setFont (uiFont (10.5f, true));
        g.drawText (id, getLocalBounds().removeFromBottom (20),
                    juce::Justification::centred, false);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && toolbar.onRestorePanel != nullptr)
            toolbar.onRestorePanel (id);
    }

    RackToolbar& toolbar;
    juce::String id;
    juce::Colour colour;
    float hover = 0.0f;
};

//==============================================================================
class RackToolbar::RackChip final : public juce::Component
{
public:
    RackChip (RackToolbar& t, juce::File f) : toolbar (t), file (std::move (f))
    {
        setRepaintsOnMouseActivity (true);
    }

    void tick()
    {
        const auto target = isMouseOverOrDragging() ? 1.0f : 0.0f;
        const auto next = hover + (target - hover) * 0.22f;
        if (std::abs (next - hover) > 0.001f)
        {
            hover = next;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (getWidth() <= 2 || getHeight() <= 2)
            return;

        const auto lift = hover * 1.5f;
        const auto r = getLocalBounds().toFloat().reduced (1.0f).translated (0.0f, -lift);
        juce::DropShadow (juce::Colours::black.withAlpha (0.42f + hover * 0.18f),
                          8 + juce::roundToInt (hover * 3.0f), { 0, 3 })
            .drawForRectangle (g, r.getSmallestIntegerContainer());
        juce::ColourGradient fill (juce::Colour (0xff252e3b).interpolatedWith (colours::cueYellow, 0.04f + hover * 0.08f),
                                   r.getX(), r.getY(), juce::Colour (0xff080b11),
                                   r.getX(), r.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (colours::cueYellow.withAlpha (0.18f + hover * 0.62f));
        g.drawRoundedRectangle (r.reduced (0.5f), 13.5f, 1.0f);

        // little rack glyph
        g.setColour (colours::cueYellow.withAlpha (0.68f + hover * 0.32f));
        const auto gx = r.getCentreX() - 8.0f;
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j)
                g.drawRect (juce::Rectangle<float> (gx + (float) j * 9.0f,
                                                    r.getY() + 5.0f + (float) i * 8.0f,
                                                    7.0f, 6.0f), 1.2f);

        g.setColour (juce::Colours::white.withAlpha (0.66f + hover * 0.34f));
        g.setFont (uiFont (10.0f, true));
        g.drawText (file.getFileNameWithoutExtension(),
                    getLocalBounds().removeFromBottom (20),
                    juce::Justification::centred, false);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()))
            return;

        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "LOAD");
            m.addItem (2, "DELETE");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                             [this] (int result)
                             {
                                 if (result == 1 && toolbar.onLoadRack != nullptr)   toolbar.onLoadRack (file);
                                 if (result == 2 && toolbar.onDeleteRack != nullptr) toolbar.onDeleteRack (file);
                             });
        }
        else if (toolbar.onLoadRack != nullptr)
        {
            toolbar.onLoadRack (file);
        }
    }

    RackToolbar& toolbar;
    juce::File file;
    float hover = 0.0f;
};

//==============================================================================
class RackToolbar::SaveChip final : public juce::Component
{
public:
    explicit SaveChip (RackToolbar& t) : toolbar (t)   { setRepaintsOnMouseActivity (true); }

    void tick()
    {
        const auto target = isMouseOverOrDragging() ? 1.0f : 0.0f;
        const auto next = hover + (target - hover) * 0.22f;
        if (std::abs (next - hover) > 0.001f)
        {
            hover = next;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (getWidth() <= 2 || getHeight() <= 2)
            return;

        const auto lift = hover * 1.5f;
        const auto r = getLocalBounds().toFloat().reduced (1.0f).translated (0.0f, -lift);
        juce::DropShadow (juce::Colours::black.withAlpha (0.42f + hover * 0.18f),
                          8 + juce::roundToInt (hover * 3.0f), { 0, 3 })
            .drawForRectangle (g, r.getSmallestIntegerContainer());
        juce::ColourGradient fill (juce::Colour (0xff252e3b), r.getX(), r.getY(),
                                   juce::Colour (0xff080b11), r.getX(), r.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (juce::Colours::white.withAlpha (0.20f + hover * 0.55f));
        g.drawRoundedRectangle (r.reduced (0.5f), 13.5f, 1.0f);

        const auto c = juce::Point<float> (r.getCentreX(), r.getY() + 21.0f);
        g.drawLine (c.x - 7.0f, c.y, c.x + 7.0f, c.y, 1.8f);
        g.drawLine (c.x, c.y - 7.0f, c.x, c.y + 7.0f, 1.8f);

        g.setFont (uiFont (10.0f, true));
        g.drawText ("SAVE RACK", getLocalBounds().removeFromBottom (20),
                    juce::Justification::centred, false);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && toolbar.onSaveRack != nullptr)
            toolbar.onSaveRack();
    }

    RackToolbar& toolbar;
    float hover = 0.0f;
};

//==============================================================================
// Toolbar
//==============================================================================
RackToolbar::RackToolbar()
{
    saveChip = std::make_unique<SaveChip> (*this);
    addAndMakeVisible (*saveChip);
    startTimerHz (24);
}

RackToolbar::~RackToolbar() = default;

void RackToolbar::timerCallback()
{
    phase += 1.0f / 24.0f;

    for (auto* chip : moduleChips)
    {
        chip->tick();
        chip->repaint();
    }
    for (auto* chip : rackChips)
        chip->tick();
    saveChip->tick();
}

void RackToolbar::setUnusedPanels (const std::vector<ModuleEntry>& entries)
{
    moduleChips.clear();
    for (const auto& e : entries)
        addAndMakeVisible (moduleChips.add (new ModuleChip (*this, e.id, e.colour)));
    resized();
    repaint();
}

void RackToolbar::setRackFiles (const juce::Array<juce::File>& files)
{
    rackChips.clear();
    for (const auto& f : files)
        addAndMakeVisible (rackChips.add (new RackChip (*this, f)));
    resized();
    repaint();
}

void RackToolbar::resized()
{
    auto r = getLocalBounds().reduced (10, 7);

    // racks grow from the right
    saveChip->setBounds (r.removeFromRight (96));
    r.removeFromRight (6);
    for (auto* chip : rackChips)
    {
        chip->setBounds (r.removeFromRight (104));
        r.removeFromRight (6);
    }

    // unused modules from the left (after the section label)
    r.removeFromLeft (72);
    for (auto* chip : moduleChips)
    {
        chip->setBounds (r.removeFromLeft (96));
        r.removeFromLeft (6);
    }
}

void RackToolbar::paint (juce::Graphics& g)
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    const auto bounds = getLocalBounds().toFloat();
    juce::ColourGradient dock (juce::Colour (0xff161d28).withAlpha (0.98f),
                               bounds.getX(), bounds.getY(),
                               juce::Colour (0xff080b11).withAlpha (0.99f),
                               bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill (dock);
    g.fillRect (bounds);
    g.setColour (juce::Colours::white.withAlpha (0.11f));
    g.drawLine (0.0f, 0.5f, (float) getWidth(), 0.5f, 1.0f);

    g.setColour (juce::Colours::white.withAlpha (0.72f));
    g.setFont (uiFont (10.5f, true));
    g.drawFittedText ("AVAILABLE", 10, 8, 64, juce::jmax (0, getHeight() - 16),
                      juce::Justification::centredLeft, 1);

    if (moduleChips.isEmpty())
    {
        g.setColour (juce::Colours::white.withAlpha (0.34f));
        g.setFont (uiFont (10.5f, true));
        g.drawText ("ALL MODULES RACKED", 82, 0, 220, getHeight(),
                    juce::Justification::centredLeft, false);
    }
}

//==============================================================================
// Animated chip icons: a tiny living glyph per module
//==============================================================================
void RackToolbar::drawModuleIcon (juce::Graphics& g, const juce::String& id,
                                  juce::Rectangle<float> a, float t, juce::Colour c)
{
    const auto cx = a.getCentreX(), cy = a.getCentreY();
    g.setColour (c);

    if (id == "EQ")
    {
        for (int i = 0; i < 10; ++i)
        {
            const auto h = 4.0f + 6.0f * (0.5f + 0.5f * std::sin (t * 2.1f + (float) i * 0.72f));
            const auto x = cx - 13.5f + (float) i * 3.0f;
            g.fillRect (x, cy + 7.0f - h, 1.5f, h);
        }
    }
    else if (id == "COMP")
    {
        const auto gap = 5.0f + 3.5f * std::sin (t * 2.4f);
        g.drawLine (cx - 10.0f, cy - gap, cx + 10.0f, cy - gap, 1.6f);
        g.drawLine (cx - 10.0f, cy + gap, cx + 10.0f, cy + gap, 1.6f);
        g.drawLine (cx, cy - gap + 2.0f, cx, cy + gap - 2.0f, 1.0f);
    }
    else if (id == "LIM")
    {
        juce::Path p;
        for (int i = 0; i <= 20; ++i)
        {
            const auto x = cx - 11.0f + (float) i * 1.1f;
            const auto v = juce::jmin (4.5f, 8.0f * std::abs (std::sin ((float) i * 0.55f + t * 3.0f)));
            i == 0 ? p.startNewSubPath (x, cy + 3.0f - v) : p.lineTo (x, cy + 3.0f - v);
        }
        g.strokePath (p, juce::PathStrokeType (1.3f));
        g.drawLine (cx - 12.0f, cy - 2.0f, cx + 12.0f, cy - 2.0f, 1.0f);
    }
    else if (id == "CUE")
    {
        const auto r = 7.0f + 1.5f * std::sin (t * 1.8f);
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.4f);
        const auto p = juce::Point<float> (cx, cy).getPointOnCircumference (r, t * 1.3f);
        g.fillEllipse (p.x - 1.6f, p.y - 1.6f, 3.2f, 3.2f);
    }
    else if (id == "MASTER")
    {
        for (int i = 0; i < 3; ++i)
        {
            const auto h = 5.0f + 6.0f * (0.5f + 0.5f * std::sin (t * 3.2f + (float) i * 2.1f));
            g.fillRect (cx - 8.0f + (float) i * 6.0f, cy + 7.0f - h, 4.0f, h);
        }
    }
    else if (id == "DLY")
    {
        for (auto sx : { cx - 7.0f, cx + 7.0f })
        {
            g.drawEllipse (sx - 6.0f, cy - 6.0f, 12.0f, 12.0f, 1.2f);
            for (int i = 0; i < 3; ++i)
            {
                const auto ang = t * 2.6f * (sx < cx ? 1.0f : -1.0f)
                               + (float) i * (juce::MathConstants<float>::twoPi / 3.0f);
                const auto p = juce::Point<float> (sx, cy).getPointOnCircumference (4.0f, ang);
                g.drawLine (sx, cy, p.x, p.y, 1.2f);
            }
        }
    }
    else if (id == "VERB")
    {
        for (int k = 0; k < 3; ++k)
        {
            const auto ring = std::fmod (t * 0.45f + (float) k / 3.0f, 1.0f);
            const auto r = 2.0f + ring * 9.0f;
            g.setColour (c.withAlpha ((1.0f - ring) * 0.9f));
            g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.2f);
        }
    }
    else if (id == "CRUSH")
    {
        for (int i = 0; i < 9; ++i)
        {
            const auto on = std::sin (t * 3.0f + (float) (i * 37 % 9)) > 0.1f;
            const auto x = cx - 9.0f + (float) (i % 3) * 7.0f;
            const auto y = cy - 9.0f + (float) (i / 3) * 7.0f;
            if (on) g.fillRect (x, y, 5.0f, 5.0f);
            else    g.drawRect (juce::Rectangle<float> (x, y, 5.0f, 5.0f), 0.8f);
        }
    }
    else if (id == "IMG")
    {
        const auto w = 7.0f + 5.0f * (0.5f + 0.5f * std::sin (t * 1.7f));
        g.drawEllipse (cx - w, cy - 6.0f, w * 2.0f, 12.0f, 1.2f);
        g.fillEllipse (cx - w - 1.5f, cy - 1.5f, 3.0f, 3.0f);
        g.fillEllipse (cx + w - 1.5f, cy - 1.5f, 3.0f, 3.0f);
    }
    else if (id == "HALF")
    {
        // short wave on top, stretched wave at half scroll speed below
        for (int wv = 0; wv < 2; ++wv)
        {
            juce::Path p;
            const auto stretch = wv == 0 ? 1.0f : 2.0f;
            for (int i = 0; i <= 22; ++i)
            {
                const auto x = cx - 11.0f + (float) i;
                const auto y = cy + ((float) wv - 0.5f) * 8.0f
                             + 3.0f * std::sin ((float) i * 0.85f / stretch + t * 3.0f / stretch);
                i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
            }
            g.setColour (c.withAlpha (wv == 0 ? 0.65f : 1.0f));
            g.strokePath (p, juce::PathStrokeType (1.2f));
        }
    }
    else if (id == "AMP")
    {
        // glowing tube with flicker
        const auto glow = 0.55f + 0.35f * std::sin (t * 5.2f) * std::sin (t * 1.7f);
        juce::Rectangle<float> tube (cx - 5.0f, cy - 9.0f, 10.0f, 18.0f);
        g.setColour (c.withAlpha (glow * 0.35f));
        g.fillEllipse (tube.expanded (5.0f, 3.0f));
        g.setColour (c.withAlpha (0.9f));
        g.drawRoundedRectangle (tube, 5.0f, 1.2f);
        g.setColour (c.withAlpha (0.4f + 0.6f * glow));
        g.drawLine (cx, tube.getY() + 4.0f, cx, tube.getBottom() - 4.0f, 1.8f);
        g.fillRect (cx - 3.5f, tube.getBottom(), 7.0f, 2.0f);
    }
    else if (id == "CHORUS" || id == "FLANGER" || id == "FLANGUS")
    {
        const auto waves = id == "CHORUS" ? 2 : (id == "FLANGER" ? 1 : 3);
        for (int wv = 0; wv < waves; ++wv)
        {
            juce::Path p;
            for (int i = 0; i <= 22; ++i)
            {
                const auto x = cx - 11.0f + (float) i;
                const auto ph = t * (1.4f + 0.5f * (float) wv) + (float) wv * 1.9f;
                const auto y = cy + ((float) wv - (float) (waves - 1) * 0.5f) * 4.5f
                             + 3.5f * std::sin ((float) i * 0.5f + ph);
                i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
            }
            g.setColour (c.withAlpha (1.0f - 0.25f * (float) wv));
            g.strokePath (p, juce::PathStrokeType (1.2f));
        }
        if (id == "FLANGER")   // sweeping notch dot on the wave
        {
            const auto sweep = cx - 11.0f + 22.0f * (0.5f + 0.5f * std::sin (t * 1.1f));
            g.fillEllipse (sweep - 2.0f, cy - 2.0f, 4.0f, 4.0f);
        }
    }
}

} // namespace cue
