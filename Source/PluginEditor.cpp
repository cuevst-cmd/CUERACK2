#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <BinaryData.h>

namespace
{
    constexpr int kMargin = 10, kGap = 4;
    constexpr int kHeaderH = 44;
    constexpr int kToolbarH = 54;
    constexpr int kAnimMs = 240;

    // MASTER's pinned bottom-right slot. It carries the peak bars, four LUFS
    // readouts, the delivery ruler and the correlation meter, so it needs real
    // width to stay legible - it was previously the narrowest panel in the
    // rack. Proportional so it grows with the window, clamped so it never
    // starves the modules that reflow beside it.
    constexpr int kMasterMinW = 300;
    constexpr int kMasterMaxW = 470;
    constexpr float kMasterWidthFraction = 0.30f;
    constexpr int kMasterMinRowW = 240;   // leave at least this for the flow
}

//==============================================================================
CueRackAudioProcessorEditor::CueRackAudioProcessorEditor (CueRackAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p),
      eq           (p.apvts),
      comp         (p.apvts),
      limiter      (p.apvts),
      cueOrb       (p.apvts),
      master       (p.apvts),
      delay        (p.apvts),
      reverb       (p.apvts),
      crusher      (p.apvts),
      imager       (p.apvts),
      chorusPanel  (p.apvts),
      flangerPanel (p.apvts),
      flangusPanel (p.apvts),
      halftimePanel (p.apvts),
      ampPanel     (p.apvts)
{
    // The real CUE wordmark, shared with the other CUE products. The header
    // used to approximate it with a gradient ellipse and a horizontally
    // stretched "CUE." in the default sans face; the badge form puts that
    // lettering inside a circle, which is illegible at header size, so the
    // bare wordmark is what goes in the lockup.
    logo = juce::Drawable::createFromImageData (CueRackBinaryData::cue_logo_svg,
                                                (size_t) CueRackBinaryData::cue_logo_svgSize);
    jassert (logo != nullptr);

    // restore the saved theme before any component paints
    if (processorRef.apvts.state.getProperty ("uiTheme").toString() == "light")
        cue::applyTheme (cue::Theme::light);

    setLookAndFeel (&lookAndFeel);

    // id, panel, layout weight, power param, starts-in-toolbar.
    // Default rack: CUE | EQ | COMP on top,
    //               REVERB | TAPE DELAY | IMAGER | MASTER below,
    //               HALF / FLANGER / CRUSH / CHORUS / LIM / AMP / FLANGUS
    //               waiting in the toolbar.
    // A fresh instance powers up with EQ alone in circuit: every other
    // module's power parameter defaults to off (see Parameters.h), so the
    // default rack is fully laid out but audibly clean until modules are
    // switched on.
    items = { { "CUE",     &cueOrb,        300.0f, nullptr,           false, false },
              { "EQ",      &eq,            380.0f, cue::pid::eqOn,    false, false },
              { "COMP",    &comp,          300.0f, cue::pid::compOn,  false, false },
              { "VERB",    &reverb,        330.0f, cue::pid::revOn,   false, false },
              { "DLY",     &delay,         300.0f, cue::pid::dlyOn,   false, false },
              { "IMG",     &imager,        268.0f, cue::pid::imgOn,   false, false },
              { "MASTER",  &master,          0.0f, nullptr,           false, true  },
              { "HALF",    &halftimePanel, 250.0f, cue::pid::htOn,    true,  false },
              { "FLANGER", &flangerPanel,  230.0f, cue::pid::flOn,    true,  false },
              { "CRUSH",   &crusher,       250.0f, cue::pid::crushOn, true,  false },
              { "CHORUS",  &chorusPanel,   250.0f, cue::pid::chOn,    true,  false },
              { "LIM",     &limiter,       165.0f, cue::pid::limOn,   true,  false },
              { "AMP",     &ampPanel,      300.0f, cue::pid::ampOn,   true,  false },
              { "FLANGUS", &flangusPanel,  230.0f, cue::pid::fgOn,    true,  false } };

    for (auto& item : items)
    {
        addAndMakeVisible (*item.panel);
        item.panel->setPinned (item.pinned);
        if (! item.pinned)
            wirePanel (item);
    }

    loadArrangement();

    // ---- toolbar ---------------------------------------------------------
    addAndMakeVisible (toolbar);
    toolbar.onRestorePanel = [this] (const juce::String& id) { restorePanel (id); };
    toolbar.onClearRack    = [this] { clearRack(); };
    toolbar.onSaveRack     = [this] { saveRack(); };
    toolbar.onLoadRack     = [this] (const juce::File& f) { loadRackFile (f); };
    toolbar.onDeleteRack   = [this] (const juce::File& f) { deleteRackFile (f); };
    syncToolbar();

    // ---- update check (top-right of the header) --------------------------
    updateButton.setColour (juce::TextButton::buttonColourId, cue::colours::panel);
    updateButton.onClick = [this] { checkForUpdates(); };
    addAndMakeVisible (updateButton);
    refreshUpdateButton();

    // Check once per launch, quietly: an update turns the version button into
    // an offer, and anything else (up to date, offline, GitHub down) says
    // nothing at all. Only the button press opens a dialog.
    updateChecker.check ([this] (cue::UpdateChecker::Result r) { showUpdateResult (r, false); },
                         cue::UpdateChecker::Trigger::launch);

    // ---- light / dark theme toggle ---------------------------------------
    themeButton.setButtonText (cue::isLight() ? "LIGHT" : "DARK");
    themeButton.setTooltip ("Switch between light and dark themes");
    themeButton.setColour (juce::TextButton::buttonColourId, cue::colours::panel);
    themeButton.setColour (juce::TextButton::textColourOffId, cue::colours::creamDim);
    themeButton.onClick = [this] { toggleTheme(); };
    addAndMakeVisible (themeButton);

    // ---- live meters + scopes --------------------------------------------
    comp.setGRSource      ([this] { return processorRef.getCompGainReductionDb(); });
    limiter.setBandGRSource ([this] (int b) { return processorRef.getLimiterBandGRDb (b); },
                             processorRef.getLimiterNumBands());
    imager.setLevelSource ([this]
    {
        return juce::Point<float> (processorRef.getMidLevel(), processorRef.getSideLevel());
    });
    master.setMeterSource ([this] { return processorRef.readMasterMeters(); },
                           [this] { processorRef.resetLoudnessMeasurement(); });

    setResizable (true, true);
    setResizeLimits (600, 360, 2560, 1600);
    setSize (1240, 700);

    applyThemeToUi();   // make sure a restored light theme skins everything
    startTimerHz (30);
}

CueRackAudioProcessorEditor::~CueRackAudioProcessorEditor()
{
    stopTimer();
    animator.cancelAllAnimations (false);
    setLookAndFeel (nullptr);
}

//==============================================================================
void CueRackAudioProcessorEditor::timerCallback()
{
    const auto peak = juce::jlimit (0.0f, 1.0f, processorRef.getOutputLevel());
    cueOrb.getOrb().setLevel (std::sqrt (peak));
}

void CueRackAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (cue::colours::bg);

    // "CUE. RACK" lockup: the brand wordmark from the embedded SVG, then the
    // product name. Vector, so it stays sharp at any editor scale.
    constexpr float logoLeft = 16.0f;
    constexpr float logoH = 26.0f;
    const float logoY = ((float) kHeaderH - logoH) * 0.5f;
    float nameX = logoLeft;

    if (logo != nullptr)
    {
        // Width comes from the art's own aspect ratio rather than a hard-coded
        // number, so replacing the SVG cannot stretch the mark.
        const auto art = logo->getDrawableBounds();
        const auto logoW = art.getHeight() > 0.0f
                             ? logoH * art.getWidth() / art.getHeight()
                             : logoH;

        logo->drawWithin (g, { logoLeft, logoY, logoW, logoH },
                          juce::RectanglePlacement::centred, 1.0f);
        nameX = logoLeft + logoW + 10.0f;
    }

    g.setColour (cue::colours::cream);
    g.setFont (cue::monoFont (24.0f, true));
    g.drawText ("RACK", nameX, logoY, 150.0f, logoH,
                juce::Justification::centredLeft, false);

    // Thin divider line between header and modules
    g.setColour (cue::colours::line);
    g.drawLine (0.0f, (float) kHeaderH, (float) getWidth(), (float) kHeaderH, 1.0f);
}

void CueRackAudioProcessorEditor::resized()
{
    animator.cancelAllAnimations (false);
    const int by = (kHeaderH - 24) / 2;
    updateButton.setBounds (getWidth() - 120 - kMargin, by, 120, 24);
    themeButton.setBounds (getWidth() - 120 - kMargin - 66, by, 60, 24);
    toolbar.setBounds (0, getHeight() - kToolbarH, getWidth(), kToolbarH);
    rebuildTargets();
    applyLayout (false);
}

//==============================================================================
CueRackAudioProcessorEditor::RackItem* CueRackAudioProcessorEditor::itemFor (const juce::String& id)
{
    for (auto& item : items)
        if (item.id == id)
            return &item;
    return nullptr;
}

void CueRackAudioProcessorEditor::wirePanel (RackItem& item)
{
    auto* panel = item.panel;
    const auto id = item.id;

    panel->onRemoveRequested = [this, id] { removePanel (id); };

    panel->onDragStarted = [this, panel]
    {
        draggedPanel = panel;
        panel->toFront (false);
        panel->setAlpha (0.88f);
        animator.cancelAnimation (panel, false);
    };

    panel->onDragMoved = [this, panel] (juce::Point<int> desiredTopLeft)
    {
        if (draggedPanel == panel)
            updateDragPreview (desiredTopLeft, *panel);
    };

    panel->onDragFinished = [this, panel]
    {
        if (draggedPanel == panel)
        {
            draggedPanel = nullptr;
            panel->setAlpha (1.0f);
            applyLayout (true);
            saveArrangement();
        }
    };
}

//==============================================================================
void CueRackAudioProcessorEditor::loadArrangement()
{
    auto& state = processorRef.apvts.state;

    juce::StringArray allIds, defaultOrder, defaultHidden;
    for (const auto& item : items)
    {
        if (item.pinned)
            continue;                        // pinned panels are not arrangeable

        allIds.add (item.id);
        (item.defaultHidden ? defaultHidden : defaultOrder).add (item.id);
    }

    order.clear();
    hidden.clear();
    order.addTokens (state.getProperty ("uiOrder", juce::String()).toString(), ",", {});
    hidden.addTokens (state.getProperty ("uiHidden", juce::String()).toString(), ",", {});
    order.removeEmptyStrings();
    hidden.removeEmptyStrings();

    // Sessions saved before MASTER was pinned still list it. Drop it rather
    // than failing validation, which would reset the user's whole arrangement.
    for (const auto& item : items)
        if (item.pinned)
        {
            order.removeString (item.id);
            hidden.removeString (item.id);
        }

    // validate: every known id appears exactly once across order + hidden
    auto valid = order.size() + hidden.size() == allIds.size();
    for (const auto& id : allIds)
        if ((order.contains (id) ? 1 : 0) + (hidden.contains (id) ? 1 : 0) != 1)
            valid = false;

    if (! valid)
    {
        order  = defaultOrder;
        hidden = defaultHidden;
    }

    for (const auto& item : items)
        item.panel->setVisible (item.pinned || order.contains (item.id));

    publishRackOrder();
}

void CueRackAudioProcessorEditor::saveArrangement()
{
    auto& state = processorRef.apvts.state;
    state.setProperty ("uiOrder",  order.joinIntoString (","), nullptr);
    state.setProperty ("uiHidden", hidden.joinIntoString (","), nullptr);

    publishRackOrder();
}

// The ValueTree properties above are the persisted copy of the arrangement,
// but the audio thread does not read them - it reads a packed atomic that only
// CueRackAudioProcessor::restoreRackOrderFromState() refreshes, and that runs
// on prepareToPlay/setStateInformation, not on a drag. Without this call a
// reorder was purely cosmetic until the host next re-prepared the plugin: the
// panels moved and the chain did not.
//
// Parked modules are appended after the visible ones, matching what
// restoreRackOrderFromState() reconstructs from uiOrder + uiHidden, so the
// live route and the reloaded route are the same route. They are powered down
// on the way out, so their position only decides where they land if their
// power parameter is turned back on from the host.
void CueRackAudioProcessorEditor::publishRackOrder()
{
    juce::StringArray audioOrder (order);
    audioOrder.addArray (hidden);
    processorRef.setRackOrderFromUi (audioOrder);
}

void CueRackAudioProcessorEditor::syncToolbar()
{
    std::vector<cue::RackToolbar::ModuleEntry> unused;
    for (const auto& id : hidden)
        if (auto* item = itemFor (id))
            unused.push_back ({ id, item->panel->getAccent() });
    toolbar.setUnusedPanels (unused);

    auto files = racksDirectory().findChildFiles (juce::File::findFiles, false, "*.cuerack");
    files.sort();
    toolbar.setRackFiles (files);
}

//==============================================================================
// MASTER owns a fixed slice of the bottom-right corner. It is carved out
// before anything reflows, so resizing the window, reordering panels or
// parking modules in the toolbar can never move it or squeeze it.
juce::Rectangle<int> CueRackAudioProcessorEditor::reserveMasterSlot (juce::Rectangle<int>& rackArea,
                                                                     bool twoRows)
{
    auto slotRow = rackArea;
    if (twoRows)
    {
        const auto rowH = juce::jmax (0, (rackArea.getHeight() - kGap) / 2);
        slotRow = rackArea.withTop (rackArea.getBottom() - (rackArea.getHeight() - rowH - kGap));
    }

    auto width = juce::jlimit (kMasterMinW, kMasterMaxW,
                               juce::roundToInt ((float) rackArea.getWidth() * kMasterWidthFraction));

    // Never starve the flow. Below the point where both can be served, split
    // what is left rather than letting either collapse to nothing.
    width = juce::jmin (width, rackArea.getWidth() - kGap - kMasterMinRowW);
    width = juce::jmax (width, juce::jmin (rackArea.getWidth(), kMasterMinW / 2));

    // Final clamp: whatever the two rules above settle on, the flow row it is
    // carved from must not end up with a negative width.
    width = juce::jlimit (0, juce::jmax (0, rackArea.getWidth() - kGap), width);

    const juce::Rectangle<int> slot (slotRow.getRight() - width, slotRow.getY(),
                                     width, slotRow.getHeight());

    // Hand back the rack area with the slot's column removed from the row it
    // sits in. The flow layout below only ever sees plain rectangles.
    rackArea = rackArea.withTrimmedRight (twoRows ? 0 : width + kGap);
    return slot;
}

void CueRackAudioProcessorEditor::rebuildTargets()
{
    targets.clear();

    auto area = getLocalBounds().withTrimmedBottom (kToolbarH).withTrimmedTop (kHeaderH).reduced (kMargin);
    if (area.isEmpty())
        return;

    std::vector<RackItem*> visible;
    float totalWeight = 0.0f;
    for (const auto& id : order)
        if (auto* item = itemFor (id); item != nullptr && ! item->pinned)
        {
            visible.push_back (item);
            totalWeight += item->weight;
        }

    const auto twoRows = visible.size() > 2;
    const auto masterSlot = reserveMasterSlot (area, twoRows);
    for (const auto& item : items)
        if (item.pinned)
            targets[item.id] = masterSlot;

    if (visible.empty() || area.isEmpty())
        return;

    const auto rowH = twoRows ? juce::jmax (0, (area.getHeight() - kGap) / 2) : area.getHeight();
    const auto topRowW    = area.getWidth();
    const auto bottomRowW = twoRows ? juce::jmax (1, area.getWidth() - masterSlot.getWidth() - kGap)
                                    : area.getWidth();

    // Split by available width, not down the middle: the bottom row is
    // narrower by MASTER's column, so an even weight split would leave its
    // panels visibly squashed against the top row's.
    const auto topShare = (float) topRowW / (float) (topRowW + bottomRowW);

    size_t rowBreak = visible.size();
    if (twoRows)
    {
        float acc = 0.0f;
        for (size_t i = 0; i < visible.size(); ++i)
        {
            if (i > 0 && acc + visible[i]->weight * 0.5f >= totalWeight * topShare)
            {
                rowBreak = i;
                break;
            }
            acc += visible[i]->weight;
        }
        rowBreak = juce::jlimit ((size_t) 1, visible.size() - 1, rowBreak);
    }

    const auto layoutRow = [&] (size_t begin, size_t end, juce::Rectangle<int> rowArea)
    {
        if (begin >= end)
            return;

        float rowWeight = 0.0f;
        for (size_t i = begin; i < end; ++i)
            rowWeight += visible[i]->weight;
        rowWeight = juce::jmax (1.0f, rowWeight);

        const auto usableW = rowArea.getWidth() - kGap * (int) (end - begin - 1);
        auto x = rowArea.getX();

        for (size_t i = begin; i < end; ++i)
        {
            const auto w = juce::jmax (0, (i == end - 1)
                               ? rowArea.getRight() - x
                               : juce::roundToInt ((float) usableW * visible[i]->weight / rowWeight));
            targets[visible[i]->id] = { x, rowArea.getY(), w, juce::jmax (0, rowArea.getHeight()) };
            x += w + kGap;
        }
    };

    if (! twoRows)
    {
        layoutRow (0, visible.size(), area);
    }
    else
    {
        layoutRow (0, rowBreak, area.removeFromTop (rowH));
        area.removeFromTop (kGap);
        layoutRow (rowBreak, visible.size(), area.withTrimmedRight (masterSlot.getWidth() + kGap));
    }
}

void CueRackAudioProcessorEditor::applyLayout (bool animate)
{
    // Driven by `targets` rather than `order`, so pinned panels (which are in
    // neither order nor hidden) are placed alongside the reflowing ones.
    for (auto& item : items)
    {
        if (item.panel == draggedPanel)
            continue;

        const auto it = targets.find (item.id);
        if (it == targets.end())
            continue;

        item.panel->setVisible (true);
        if (animate)
            animator.animateComponent (item.panel, it->second, 1.0f, kAnimMs, false, 1.0, 0.35);
        else
            item.panel->setBounds (it->second);
    }
}

//==============================================================================
void CueRackAudioProcessorEditor::updateDragPreview (juce::Point<int> desiredTopLeft,
                                                     cue::ModulePanel& panel)
{
    panel.setTopLeftPosition (desiredTopLeft);

    // nearest slot to the dragged centre (own slot included: hovering home
    // ground never causes a swap)
    const auto dragCentre = panel.getBounds().getCentre();
    juce::String nearestId;
    auto nearestDist = std::numeric_limits<int>::max();

    for (const auto& [id, rect] : targets)
    {
        // MASTER's slot is pinned; it is not a drop target and swapping with
        // it would silently do nothing.
        if (auto* item = itemFor (id); item != nullptr && item->pinned)
            continue;

        const auto d = rect.getCentre().getDistanceSquaredFrom (dragCentre);
        if (d < nearestDist)
        {
            nearestDist = d;
            nearestId = id;
        }
    }

    juce::String dragId;
    for (const auto& item : items)
        if (item.panel == &panel)
            dragId = item.id;

    if (nearestId.isEmpty() || nearestId == dragId)
        return;

    const auto from = order.indexOf (dragId);
    const auto to   = order.indexOf (nearestId);
    if (from >= 0 && to >= 0 && from != to)
    {
        order.move (from, to);
        rebuildTargets();
        applyLayout (true);
    }
}

//==============================================================================
// Racking and un-racking a module writes its power switch from code rather
// than from a control, so the gesture has to be announced by hand. Hosts in
// touch/latch automation-write modes only record a value that arrives between
// begin and end; without them, powering a module off never lands in the lane.
void CueRackAudioProcessorEditor::setPowerParam (const char* paramID, bool shouldBeOn)
{
    auto* param = processorRef.apvts.getParameter (paramID);
    if (param == nullptr)
        return;

    param->beginChangeGesture();
    param->setValueNotifyingHost (shouldBeOn ? 1.0f : 0.0f);
    param->endChangeGesture();
}

// Takes one module out of circuit and shrinks it away towards the toolbar.
// The caller owns the order/hidden bookkeeping and the relayout that follows,
// so this can serve both a single "x" and a whole-rack clear.
void CueRackAudioProcessorEditor::parkPanel (RackItem& item)
{
    if (item.powerParam != nullptr)
        setPowerParam (item.powerParam, false);

    auto* panel = item.panel;
    const auto target = panel->getBounds().withSizeKeepingCentre (
                            juce::jmax (40, panel->getWidth() / 2),
                            juce::jmax (40, panel->getHeight() / 2));
    animator.animateComponent (panel, target, 0.0f, 180, true, 1.0, 0.6);

    juce::Component::SafePointer<juce::Component> safe (panel);
    juce::Timer::callAfterDelay (200, [safe]
    {
        if (safe != nullptr)
        {
            safe->setVisible (false);
            safe->setAlpha (1.0f);
        }
    });
}

void CueRackAudioProcessorEditor::removePanel (const juce::String& id)
{
    auto* item = itemFor (id);
    if (item == nullptr || ! order.contains (id) || order.size() <= 1)
        return;

    order.removeString (id);
    hidden.addIfNotAlreadyThere (id);
    parkPanel (*item);

    rebuildTargets();
    applyLayout (true);
    syncToolbar();
    saveArrangement();
}

void CueRackAudioProcessorEditor::restorePanel (const juce::String& id)
{
    auto* item = itemFor (id);
    if (item == nullptr || ! hidden.contains (id))
        return;

    hidden.removeString (id);
    order.add (id);

    if (item->powerParam != nullptr)
        setPowerParam (item->powerParam, true);

    rebuildTargets();

    auto* panel = item->panel;
    const auto it = targets.find (id);
    if (it != targets.end())
    {
        panel->setBounds (it->second.withSizeKeepingCentre (juce::jmax (40, it->second.getWidth() / 2),
                                                            juce::jmax (40, it->second.getHeight() / 2)));
        panel->setAlpha (0.0f);
        panel->setVisible (true);
        animator.animateComponent (panel, it->second, 1.0f, kAnimMs, false, 1.0, 0.35);
    }

    applyLayout (true);
    syncToolbar();
    saveArrangement();
}

// Empties the rack: every module powers down and returns to the toolbar, in
// the order it sat in, so the chip row reads like the rack that was there.
// MASTER is pinned and stays; the "x" on a panel deliberately refuses to
// remove the last one, and this is the way to an empty rack.
void CueRackAudioProcessorEditor::clearRack()
{
    if (order.isEmpty())
        return;

    for (const auto& id : order)
        if (auto* item = itemFor (id))
        {
            hidden.addIfNotAlreadyThere (id);
            parkPanel (*item);
        }

    order.clear();

    rebuildTargets();
    applyLayout (true);
    syncToolbar();
    saveArrangement();
}

//==============================================================================
juce::File CueRackAudioProcessorEditor::racksDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("CUE").getChildFile ("CUERACK").getChildFile ("Racks");
    dir.createDirectory();
    return dir;
}

void CueRackAudioProcessorEditor::saveRack()
{
    saveArrangement();                                     // arrangement travels with the rack

    auto dir = racksDirectory();
    int n = 1;
    while (dir.getChildFile ("RACK-" + juce::String (n) + ".cuerack").existsAsFile())
        ++n;

    if (auto xml = processorRef.apvts.copyState().createXml())
        xml->writeTo (dir.getChildFile ("RACK-" + juce::String (n) + ".cuerack"));

    syncToolbar();
}

void CueRackAudioProcessorEditor::loadRackFile (const juce::File& file)
{
    if (auto xml = juce::parseXML (file))
    {
        if (xml->hasTagName (processorRef.apvts.state.getType()))
        {
            processorRef.apvts.replaceState (juce::ValueTree::fromXml (*xml));

            // replaceState() is not setStateInformation(), so the processor's
            // own restore hook does not run here - loadArrangement() republishes
            // the route for us.
            loadArrangement();
            rebuildTargets();
            applyLayout (false);
            syncToolbar();
        }
    }
}

void CueRackAudioProcessorEditor::deleteRackFile (const juce::File& file)
{
    file.deleteFile();
    syncToolbar();
}

//==============================================================================
void CueRackAudioProcessorEditor::refreshUpdateButton()
{
    const auto offering = offeredVersion.isNotEmpty();

    updateButton.setButtonText (offering ? "UPDATE -> v" + offeredVersion
                                         : "v" + cue::UpdateChecker::currentVersion());
    updateButton.setTooltip (offering ? "CUE RACK v" + offeredVersion + " is available"
                                      : "Check for CUE RACK updates on GitHub");
    updateButton.setColour (juce::TextButton::textColourOffId,
                            offering ? cue::colours::cueEmber : cue::colours::creamDim);
    updateButton.repaint();
}

void CueRackAudioProcessorEditor::checkForUpdates()
{
    updateButton.setEnabled (false);
    updateButton.setButtonText ("CHECKING...");

    updateChecker.check ([this] (cue::UpdateChecker::Result r) { showUpdateResult (r, true); });
}

void CueRackAudioProcessorEditor::showUpdateResult (const cue::UpdateChecker::Result& r,
                                                    bool userInitiated)
{
    if (r.status == cue::UpdateChecker::Status::updateAvailable)
        offeredVersion = r.latestVersion;
    else if (r.status == cue::UpdateChecker::Status::upToDate)
        offeredVersion.clear();   // a failure leaves any standing offer alone

    updateButton.setEnabled (true);
    refreshUpdateButton();

    // The automatic check speaks through the button only. Interrupting a
    // session with a dialog nobody asked for is what makes updaters hated.
    if (! userInitiated)
        return;

    using Icon = juce::MessageBoxIconType;

    switch (r.status)
    {
        case cue::UpdateChecker::Status::updateAvailable:
        {
            const auto target = r.installerUrl.isNotEmpty() ? r.installerUrl
                                                            : r.releasePageUrl;

            juce::NativeMessageBox::showYesNoBox (
                Icon::InfoIcon,
                "Update available",
                "CUE RACK v" + r.latestVersion + " is available "
                "(you have v" + r.currentVersion + ").\n\n"
                "Download the installer now?",
                this,
                juce::ModalCallbackFunction::create ([target] (int result)
                {
                    if (result == 1)
                        juce::URL (target).launchInDefaultBrowser();
                }));
            break;
        }

        case cue::UpdateChecker::Status::upToDate:
            juce::NativeMessageBox::showMessageBoxAsync (
                Icon::InfoIcon,
                "You're up to date",
                "CUE RACK v" + r.currentVersion + " is the latest version.",
                this);
            break;

        case cue::UpdateChecker::Status::failed:
        default:
            juce::NativeMessageBox::showMessageBoxAsync (
                Icon::WarningIcon,
                "Update check failed",
                r.message.isNotEmpty() ? r.message
                                       : juce::String ("Could not check for updates."),
                this);
            break;
    }
}

//==============================================================================
void CueRackAudioProcessorEditor::toggleTheme()
{
    cue::applyTheme (cue::isLight() ? cue::Theme::dark : cue::Theme::light);
    processorRef.apvts.state.setProperty ("uiTheme", cue::isLight() ? "light" : "dark", nullptr);
    applyThemeToUi();
}

void CueRackAudioProcessorEditor::applyThemeToUi()
{
    // 1) foundation colours already swapped by applyTheme(); refresh everything
    //    that cached one at construction time.
    lookAndFeel.refreshColours();
    for (auto& item : items)
        item.panel->refreshColours();
    master.refreshColours();

    // 2) re-skin the header buttons (their colours are set explicitly)
    for (auto* b : { &updateButton, &themeButton })
    {
        b->setColour (juce::TextButton::buttonColourId, cue::colours::panel);
        b->setColour (juce::TextButton::textColourOffId, cue::colours::creamDim);
    }
    themeButton.setButtonText (cue::isLight() ? "LIGHT" : "DARK");
    refreshUpdateButton();   // re-applies the offer colour the loop just cleared

    // 3) notify the whole tree (toolbar chips, orb, panels) + repaint
    sendLookAndFeelChange();
    repaint();
}
