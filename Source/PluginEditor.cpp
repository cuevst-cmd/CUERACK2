#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr int kMargin = 10, kGap = 4;
    constexpr int kHeaderH = 44;
    constexpr int kToolbarH = 54;
    constexpr int kAnimMs = 240;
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
    // restore the saved theme before any component paints
    if (processorRef.apvts.state.getProperty ("uiTheme").toString() == "light")
        cue::applyTheme (cue::Theme::light);

    setLookAndFeel (&lookAndFeel);

    // id, panel, layout weight, power param, starts-in-toolbar.
    // Default rack: EQ | COMP | LIMITER | CUE on top,
    //               TAPE DELAY | REVERB | CRUSHER | IMAGER | MASTER below,
    //               CHORUS / FLANGER / FLANGUS / HALF / AMP waiting in the toolbar.
    items = { { "EQ",      &eq,           380.0f, cue::pid::eqOn,    false },
              { "COMP",    &comp,         300.0f, cue::pid::compOn,  false },
              { "LIM",     &limiter,      165.0f, cue::pid::limOn,   false },
              { "CUE",     &cueOrb,       300.0f, nullptr,           false },
              { "DLY",     &delay,        300.0f, cue::pid::dlyOn,   false },
              { "VERB",    &reverb,       330.0f, cue::pid::revOn,   false },
              { "CRUSH",   &crusher,      250.0f, cue::pid::crushOn, false },
              { "IMG",     &imager,       268.0f, cue::pid::imgOn,   false },
              { "MASTER",  &master,       210.0f, nullptr,           false },
              { "CHORUS",  &chorusPanel,  250.0f, cue::pid::chOn,    true  },
              { "FLANGER", &flangerPanel, 230.0f, cue::pid::flOn,    true  },
              { "FLANGUS", &flangusPanel, 230.0f, cue::pid::fgOn,    true  },
              { "HALF",    &halftimePanel, 250.0f, cue::pid::htOn,   true  },
              { "AMP",     &ampPanel,      300.0f, cue::pid::ampOn,  true  } };

    for (auto& item : items)
    {
        addAndMakeVisible (*item.panel);
        wirePanel (item);
    }

    loadArrangement();

    // ---- toolbar ---------------------------------------------------------
    addAndMakeVisible (toolbar);
    toolbar.onRestorePanel = [this] (const juce::String& id) { restorePanel (id); };
    toolbar.onSaveRack     = [this] { saveRack(); };
    toolbar.onLoadRack     = [this] (const juce::File& f) { loadRackFile (f); };
    toolbar.onDeleteRack   = [this] (const juce::File& f) { deleteRackFile (f); };
    syncToolbar();

    // ---- update check (top-right of the header) --------------------------
    updateButton.setTooltip ("Check for CUE RACK updates on GitHub");
    updateButton.setColour (juce::TextButton::buttonColourId, cue::colours::panel);
    updateButton.setColour (juce::TextButton::textColourOffId, cue::colours::creamDim);
    updateButton.onClick = [this] { checkForUpdates(); };
    addAndMakeVisible (updateButton);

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

    // Draw the CUE logo icon at top left
    const float logoX = 16.0f;
    const float logoY = 9.0f;
    const float logoSize = 26.0f;

    // Circle background with orange-peach gradient matching the CUE logo
    juce::ColourGradient grad (cue::colours::cuePeach, logoX + logoSize, logoY,
                               cue::colours::cueOrange, logoX, logoY + logoSize, false);
    g.setGradientFill (grad);
    g.fillEllipse (logoX, logoY, logoSize, logoSize);

    // "CUE." text inside the circle (rendered wide and bold)
    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::Font::getDefaultSansSerifFontName(), 7.8f, juce::Font::bold).withHorizontalScale (1.4f));
    g.drawText ("CUE.", logoX, logoY, logoSize, logoSize, juce::Justification::centred, false);

    // "RACK" text next to the logo (centered vertically in the header area)
    g.setColour (cue::colours::cream);
    g.setFont (cue::monoFont (16.0f, true));
    g.drawText ("RACK", logoX + logoSize + 8.0f, logoY, 150.0f, logoSize, juce::Justification::centredLeft, false);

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
        allIds.add (item.id);
        (item.defaultHidden ? defaultHidden : defaultOrder).add (item.id);
    }

    order.clear();
    hidden.clear();
    order.addTokens (state.getProperty ("uiOrder", juce::String()).toString(), ",", {});
    hidden.addTokens (state.getProperty ("uiHidden", juce::String()).toString(), ",", {});
    order.removeEmptyStrings();
    hidden.removeEmptyStrings();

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
        item.panel->setVisible (order.contains (item.id));
}

void CueRackAudioProcessorEditor::saveArrangement()
{
    auto& state = processorRef.apvts.state;
    state.setProperty ("uiOrder",  order.joinIntoString (","), nullptr);
    state.setProperty ("uiHidden", hidden.joinIntoString (","), nullptr);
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
void CueRackAudioProcessorEditor::rebuildTargets()
{
    targets.clear();

    auto area = getLocalBounds().withTrimmedBottom (kToolbarH).withTrimmedTop (kHeaderH).reduced (kMargin);
    if (order.isEmpty() || area.isEmpty())
        return;

    std::vector<RackItem*> visible;
    float totalWeight = 0.0f;
    for (const auto& id : order)
        if (auto* item = itemFor (id))
        {
            visible.push_back (item);
            totalWeight += item->weight;
        }

    size_t rowBreak = visible.size();
    if (visible.size() > 2)
    {
        float acc = 0.0f;
        for (size_t i = 0; i < visible.size(); ++i)
        {
            if (i > 0 && acc + visible[i]->weight * 0.5f >= totalWeight * 0.5f)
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
        float rowWeight = 0.0f;
        for (size_t i = begin; i < end; ++i)
            rowWeight += visible[i]->weight;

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

    if (rowBreak >= visible.size())
    {
        layoutRow (0, visible.size(), area);
    }
    else
    {
        const auto rowH = juce::jmax (0, (area.getHeight() - kGap) / 2);
        layoutRow (0, rowBreak, area.removeFromTop (rowH));
        area.removeFromTop (kGap);
        layoutRow (rowBreak, visible.size(), area);
    }
}

void CueRackAudioProcessorEditor::applyLayout (bool animate)
{
    for (const auto& id : order)
    {
        auto* item = itemFor (id);
        if (item == nullptr || item->panel == draggedPanel)
            continue;

        const auto it = targets.find (id);
        if (it == targets.end())
            continue;

        item->panel->setVisible (true);
        if (animate)
            animator.animateComponent (item->panel, it->second, 1.0f, kAnimMs, false, 1.0, 0.35);
        else
            item->panel->setBounds (it->second);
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
void CueRackAudioProcessorEditor::removePanel (const juce::String& id)
{
    auto* item = itemFor (id);
    if (item == nullptr || ! order.contains (id) || order.size() <= 1)
        return;

    order.removeString (id);
    hidden.addIfNotAlreadyThere (id);

    if (item->powerParam != nullptr)
        if (auto* param = processorRef.apvts.getParameter (item->powerParam))
            param->setValueNotifyingHost (0.0f);

    auto* panel = item->panel;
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
        if (auto* param = processorRef.apvts.getParameter (item->powerParam))
            param->setValueNotifyingHost (1.0f);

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
void CueRackAudioProcessorEditor::checkForUpdates()
{
    updateButton.setEnabled (false);
    updateButton.setButtonText ("CHECKING...");

    updateChecker.check ([this] (cue::UpdateChecker::Result r) { showUpdateResult (r); });
}

void CueRackAudioProcessorEditor::showUpdateResult (const cue::UpdateChecker::Result& r)
{
    updateButton.setEnabled (true);
    updateButton.setButtonText ("v" + r.currentVersion);

    using Icon = juce::MessageBoxIconType;

    switch (r.status)
    {
        case cue::UpdateChecker::Status::updateAvailable:
        {
            const auto target = r.installerUrl.isNotEmpty() ? r.installerUrl
                                                            : r.releasePageUrl;
            updateButton.setButtonText ("UPDATE -> v" + r.latestVersion);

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

    // 3) notify the whole tree (toolbar chips, orb, panels) + repaint
    sendLookAndFeelChange();
    repaint();
}
