#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
    constexpr int kMargin = 14, kGap = 12;
    constexpr int kHeaderH = 60;
    constexpr int kPerformanceH = 96;
    constexpr int kToolbarH = 78;
    constexpr int kCardH = 196;
    constexpr int kEqCardH = 224;
    constexpr int kMasterCardH = 216;
    constexpr int kBoardMaxW = 1440;
    constexpr int kAnimMs = 320;

    bool isWideCard (const juce::String& id)
    {
        return id == "EQ" || id == "MASTER";
    }

    int cardHeight (const juce::String& id)
    {
        if (id == "EQ")     return kEqCardH;
        if (id == "MASTER") return kMasterCardH;
        return kCardH;
    }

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
      ampPanel     (p.apvts),
      presetManager (p.apvts)
{
    // restore the saved theme before any component paints
    if (processorRef.apvts.state.getProperty ("uiTheme").toString() == "light")
        cue::applyTheme (cue::Theme::light);

    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (rackViewport);
    rackViewport.setViewedComponent (&rackContent, false);
    rackViewport.setScrollBarsShown (true, false);
    rackViewport.setScrollBarThickness (10);
    rackViewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::never);
    rackViewport.setOpaque (false);

    cueWordmark = juce::Drawable::createFromImageData (CueRackBinaryData::cue_logo_svg,
                                                        CueRackBinaryData::cue_logo_svgSize);

    // id, panel, power param, starts-in-toolbar.
    // MASTER is normalized to the terminal row; optional modules wait in the toolbar.
    items = { { "EQ",      &eq,           cue::pid::eqOn,    false },
              { "COMP",    &comp,         cue::pid::compOn,  false },
              { "LIM",     &limiter,      cue::pid::limOn,   false },
              { "DLY",     &delay,        cue::pid::dlyOn,   false },
              { "VERB",    &reverb,       cue::pid::revOn,   false },
              { "CRUSH",   &crusher,      cue::pid::crushOn, false },
              { "IMG",     &imager,       cue::pid::imgOn,   false },
              { "MASTER",  &master,       nullptr,           false },
              { "CHORUS",  &chorusPanel,  cue::pid::chOn,    true  },
              { "FLANGER", &flangerPanel, cue::pid::flOn,    true  },
              { "FLANGUS", &flangusPanel, cue::pid::fgOn,    true  },
              { "HALF",    &halftimePanel, cue::pid::htOn,   true  },
              { "AMP",     &ampPanel,      cue::pid::ampOn,  true  } };

    for (auto& item : items)
    {
        rackContent.addAndMakeVisible (*item.panel);
        wirePanel (item);
    }
    master.setRackInteractionLocked (true);
    cueOrb.setBackgroundColour (cue::colours::bg.brighter (cue::isLight() ? 0.06f : 0.10f));
    addAndMakeVisible (cueOrb);

    loadArrangement();
    seenStateRevision = processorRef.getStateRevision();

    // ---- preset / compare / history workflow ----------------------------
    for (auto* b : { &presetButton, &presetPrev, &presetNext, &presetSave,
                     &undoButton, &redoButton, &compareA, &compareB, &compareCopy })
    {
        addAndMakeVisible (*b);
        b->setColour (juce::TextButton::buttonColourId, cue::colours::panel);
        b->setColour (juce::TextButton::textColourOffId, cue::colours::creamDim);
    }

    presetButton.setTooltip ("Browse factory and user CUE racks");
    presetButton.onClick = [this] { showPresetMenu(); };
    presetPrev.onClick   = [this] { selectRelativePreset (-1); };
    presetNext.onClick   = [this] { selectRelativePreset (1); };
    presetSave.onClick   = [this] { saveNamedPreset(); };
    undoButton.onClick   = [this] { processorRef.getUndoManager().undo(); };
    redoButton.onClick   = [this] { processorRef.getUndoManager().redo(); };
    compareA.onClick     = [this] { switchCompareSlot (0); };
    compareB.onClick     = [this] { switchCompareSlot (1); };
    compareCopy.onClick  = [this] { copyCompareSlot(); };

    compareStates[0] = processorRef.apvts.copyState();
    compareStates[1] = compareStates[0].createCopy();
    currentPreset = presetManager.findByName (
        processorRef.apvts.state.getProperty ("presetName").toString());
    refreshCompareUi();
    refreshPresetUi();

    // ---- global performance strip ---------------------------------------
    addAndMakeVisible (rackOnButton);
    rackOnButton.getProperties().set ("cueDarkCard", true);
    rackOnButton.setTooltip ("Smoothly bypass the complete rack while DSP tails keep running");
    rackOnAttachment = std::make_unique<ButtonAttachment> (processorRef.apvts, cue::pid::rackOn, rackOnButton);

    const auto setupPerformanceKnob = [this] (juce::Slider& slider, juce::Label& label,
                                               const juce::String& name, juce::Colour colour)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, false, this);
        slider.setMouseDragSensitivity (140);
        slider.setName (name);
        slider.setColour (juce::Slider::thumbColourId, colour);
        slider.textFromValueFunction = [] (double v) { return juce::String (v, 0) + " %"; };
        addAndMakeVisible (slider);

        label.setText (name.toUpperCase(), juce::dontSendNotification);
        label.setFont (cue::uiFont (10.5f, true));
        label.setColour (juce::Label::textColourId, juce::Colour (0xffa8b4c4));
        label.setJustificationType (juce::Justification::centred);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    };

    setupPerformanceKnob (rackMix, rackMixLabel, "MIX", cue::colours::cueWhite);
    setupPerformanceKnob (macroCharacter, characterLabel, "CHARACTER", cue::colours::cueRed);
    setupPerformanceKnob (macroMotion, motionLabel, "MOTION", cue::colours::cueCyan);
    setupPerformanceKnob (macroSpace, spaceLabel, "SPACE", cue::colours::cueGreen);
    setupPerformanceKnob (macroFinish, finishLabel, "FINISH", cue::colours::cueYellow);

    rackMixAttachment  = std::make_unique<SliderAttachment> (processorRef.apvts, cue::pid::rackMix, rackMix);
    characterAttachment = std::make_unique<SliderAttachment> (processorRef.apvts, cue::pid::macroCharacter, macroCharacter);
    motionAttachment    = std::make_unique<SliderAttachment> (processorRef.apvts, cue::pid::macroMotion, macroMotion);
    spaceAttachment     = std::make_unique<SliderAttachment> (processorRef.apvts, cue::pid::macroSpace, macroSpace);
    finishAttachment    = std::make_unique<SliderAttachment> (processorRef.apvts, cue::pid::macroFinish, macroFinish);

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
    setResizeLimits (920, 800, 2800, 2050);
    setSize (1180, 1000);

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
    syncHostStateIfNeeded();

    const auto peak = juce::jlimit (0.0f, 1.0f, processorRef.getOutputLevel());
    const auto visualLevel = std::sqrt (peak);
    cueOrb.setLevel (visualLevel);
    ampPanel.setLevel (visualLevel);

    const auto visibleCards = rackViewport.getViewArea();
    for (auto& item : items)
        if (item.panel->isVisible() && item.panel->getBounds().intersects (visibleCards))
            item.panel->tickCardAnimation (visualLevel);

    undoButton.setEnabled (processorRef.getUndoManager().canUndo());
    redoButton.setEnabled (processorRef.getUndoManager().canRedo());
}

void CueRackAudioProcessorEditor::syncHostStateIfNeeded()
{
    const auto revision = processorRef.getStateRevision();
    if (revision == seenStateRevision)
        return;

    seenStateRevision = revision;
    animator.cancelAllAnimations (false);
    draggedPanel = nullptr;
    for (auto& item : items)
        item.panel->setAlpha (1.0f);

    const auto wantsLight = processorRef.apvts.state.getProperty ("uiTheme").toString() == "light";
    if (wantsLight != cue::isLight())
        cue::applyTheme (wantsLight ? cue::Theme::light : cue::Theme::dark);

    loadArrangement();
    rebuildTargets();
    applyLayout (false);
    syncToolbar();
    presetManager.refresh();
    currentPreset = presetManager.findByName (
        processorRef.apvts.state.getProperty ("presetName").toString());
    refreshPresetUi();
    applyThemeToUi();
}

void CueRackAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto editorBounds = getLocalBounds().toFloat();
    const auto canvasTop = cue::isLight() ? juce::Colour (0xffedf1f6)
                                          : juce::Colour (0xff101722);
    const auto canvasBottom = cue::isLight() ? juce::Colour (0xffcbd3de)
                                             : juce::Colour (0xff06090e);
    juce::ColourGradient canvas (canvasTop, editorBounds.getCentreX(), editorBounds.getY(),
                                 canvasBottom, editorBounds.getCentreX(), editorBounds.getBottom(), false);
    g.setGradientFill (canvas);
    g.fillRect (editorBounds);

    // A broad, quiet sheen keeps the canvas dimensional without competing
    // with the black glass cards.
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (cue::isLight() ? 0.22f : 0.045f),
                                editorBounds.getX() + editorBounds.getWidth() * 0.28f,
                                editorBounds.getY() - editorBounds.getHeight() * 0.12f,
                                juce::Colours::transparentWhite,
                                editorBounds.getX() + editorBounds.getWidth() * 0.62f,
                                editorBounds.getY() + editorBounds.getHeight() * 0.58f, true);
    g.setGradientFill (sheen);
    g.fillRect (editorBounds);

    // The production CUE wordmark from Samplerv3, stacked with RACK as a lockup.
    constexpr float logoX = 14.0f;
    constexpr float logoY = 6.0f;
    constexpr float logoH = 22.0f;
    float logoW = 120.0f;
    if (cueWordmark != nullptr)
    {
        const auto drawableBounds = cueWordmark->getDrawableBounds();
        if (drawableBounds.getHeight() > 0.0f)
            logoW = logoH * drawableBounds.getWidth() / drawableBounds.getHeight();
        cueWordmark->drawWithin (g, { logoX, logoY, logoW, logoH },
                                 juce::RectanglePlacement::stretchToFit, 1.0f);
    }

    g.setColour (cue::colours::cream);
    auto rackFont = cue::uiFont (11.0f, true).withExtraKerningFactor (0.34f);
    g.setFont (rackFont);
    g.drawText ("RACK", juce::roundToInt (logoX), juce::roundToInt (logoY + logoH),
                juce::roundToInt (logoW + 18.0f), 22, juce::Justification::centredLeft, false);

    // Thin divider line between header and modules.
    g.setColour ((cue::isLight() ? juce::Colours::black : juce::Colours::white).withAlpha (0.10f));
    g.drawLine (0.0f, (float) kHeaderH, (float) getWidth(), (float) kHeaderH, 1.0f);

    // Global performance lives in its own black glass widget, mirroring the
    // same floating object language as the effect cards below it.
    const juce::Rectangle<int> performance (kMargin, kHeaderH + 7,
                                             juce::jmax (1, getWidth() - kMargin * 2),
                                             kPerformanceH - 14);
    juce::DropShadow (juce::Colours::black.withAlpha (cue::isLight() ? 0.24f : 0.54f),
                      cue::isLight() ? 16 : 20, { 0, 6 })
        .drawForRectangle (g, performance);
    const auto perf = performance.toFloat();
    juce::ColourGradient performanceFill (juce::Colour (0xff242d3a), perf.getCentreX(), perf.getY(),
                                          juce::Colour (0xff080b11), perf.getCentreX(), perf.getBottom(), false);
    g.setGradientFill (performanceFill);
    g.fillRoundedRectangle (perf, 18.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (perf.reduced (0.5f), 17.5f, 1.0f);

    constexpr int macroCellW = 98;
    constexpr int macroGroupW = macroCellW * 5;
    const auto macroStartX = ((float) getWidth() - (float) macroGroupW) * 0.5f;
    const juce::Colour macroColours[] { cue::colours::cueWhite, cue::colours::cueRed,
                                        cue::colours::cueCyan, cue::colours::cueGreen,
                                        cue::colours::cueYellow };
    for (int i = 0; i < 5; ++i)
    {
        const auto centreX = macroStartX + ((float) i + 0.5f) * (float) macroCellW;
        g.setColour (macroColours[i]);
        g.fillRoundedRectangle (centreX - 30.0f, (float) performance.getY() + 1.0f,
                                60.0f, 3.0f, 1.5f);
    }
    g.setColour (juce::Colour (0xffa8b4c4).withAlpha (0.82f));
    g.setFont (cue::uiFont (9.5f, true));
    g.drawFittedText ("GLOBAL PERFORMANCE  /  RACK MIX + MACROS", 110, performance.getY() + 5,
                      juce::jmax (0, getWidth() - 220), 14,
                      juce::Justification::centred, 1);
}

void CueRackAudioProcessorEditor::resized()
{
    animator.cancelAllAnimations (false);
    for (auto& item : items)
        if (item.panel != draggedPanel && order.contains (item.id))
            item.panel->setAlpha (1.0f);
    const int by = (kHeaderH - 26) / 2;
    updateButton.setBounds (getWidth() - 120 - kMargin, by, 120, 24);
    themeButton.setBounds (getWidth() - 120 - kMargin - 66, by, 60, 24);

    float logoW = 120.0f;
    if (cueWordmark != nullptr)
    {
        const auto drawableBounds = cueWordmark->getDrawableBounds();
        if (drawableBounds.getHeight() > 0.0f)
            logoW = 22.0f * drawableBounds.getWidth() / drawableBounds.getHeight();
    }
    constexpr int orbSize = 50;
    const int orbX = 14 + juce::roundToInt (logoW) + 10;
    cueOrb.setBounds (orbX, 5, orbSize, orbSize);

    const int headerX = orbX + orbSize + 10;
    const int headerRight = themeButton.getX() - 8;
    auto header = juce::Rectangle<int> (headerX, by, juce::jmax (0, headerRight - headerX), 24);
    presetPrev.setBounds (header.removeFromLeft (24));
    presetNext.setBounds (header.removeFromLeft (24));
    presetButton.setBounds (header.removeFromLeft (juce::jmin (220, juce::jmax (100, header.getWidth() - 260))));
    presetSave.setBounds (header.removeFromLeft (46));
    header.removeFromLeft (6);
    undoButton.setBounds (header.removeFromLeft (48));
    redoButton.setBounds (header.removeFromLeft (48));
    header.removeFromLeft (6);
    compareA.setBounds (header.removeFromLeft (24));
    compareB.setBounds (header.removeFromLeft (24));
    compareCopy.setBounds (header.removeFromLeft (42));

    rackOnButton.setBounds (16, kHeaderH + 38, 72, 30);

    constexpr int cellW = 98;
    constexpr int groupW = cellW * 5;
    auto perf = juce::Rectangle<int> ((getWidth() - groupW) / 2, kHeaderH + 20,
                                      groupW, kPerformanceH - 22);
    const auto place = [&] (juce::Slider& slider, juce::Label& label)
    {
        auto cell = perf.removeFromLeft (cellW);
        auto labelArea = cell.removeFromBottom (17);
        slider.setBounds (cell.withSizeKeepingCentre (58, 58));
        label.setBounds (labelArea);
    };
    place (rackMix, rackMixLabel);
    place (macroCharacter, characterLabel);
    place (macroMotion, motionLabel);
    place (macroSpace, spaceLabel);
    place (macroFinish, finishLabel);

    const auto rackTop = kHeaderH + kPerformanceH;
    const auto rackH = juce::jmax (0, getHeight() - rackTop - kToolbarH);
    toolbar.setBounds (0, getHeight() - kToolbarH, getWidth(), kToolbarH);
    rackViewport.setBounds (0, rackTop, getWidth(), rackH);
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
    const auto wantsLight = state.getProperty ("uiTheme").toString() == "light";
    const auto themeChanged = wantsLight != cue::isLight();
    if (themeChanged)
        cue::applyTheme (wantsLight ? cue::Theme::light : cue::Theme::dark);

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

    // CUE became a permanent header visual; migrate existing saved racks
    // without discarding the rest of their module order.
    order.removeString ("CUE");
    hidden.removeString ("CUE");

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

    keepMasterLast();

    for (const auto& item : items)
        item.panel->setVisible (order.contains (item.id));

    publishRackOrder();
    if (themeChanged)
        applyThemeToUi();
}

void CueRackAudioProcessorEditor::saveArrangement()
{
    keepMasterLast();
    auto& state = processorRef.apvts.state;
    state.setProperty ("uiOrder",  order.joinIntoString (","), nullptr);
    state.setProperty ("uiHidden", hidden.joinIntoString (","), nullptr);
    publishRackOrder();
}

void CueRackAudioProcessorEditor::keepMasterLast()
{
    hidden.removeString ("MASTER");
    order.removeString ("MASTER");
    order.add ("MASTER");
}

void CueRackAudioProcessorEditor::publishRackOrder()
{
    keepMasterLast();
    auto completeOrder = order;
    for (const auto& id : hidden)
        completeOrder.addIfNotAlreadyThere (id);
    processorRef.setRackOrderFromUi (completeOrder);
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
void CueRackAudioProcessorEditor::showPresetMenu()
{
    presetManager.refresh();
    juce::PopupMenu menu;
    juce::StringArray categories;
    for (const auto& entry : presetManager.getEntries())
        categories.addIfNotAlreadyThere (entry.category);

    for (const auto& category : categories)
    {
        juce::PopupMenu sub;
        const auto& entries = presetManager.getEntries();
        for (int i = 0; i < (int) entries.size(); ++i)
            if (entries[(size_t) i].category == category)
                sub.addItem (i + 1, entries[(size_t) i].name, true, i == currentPreset);
        menu.addSubMenu (category, sub);
    }

    menu.addSeparator();
    menu.addItem (9001, "SAVE CURRENT RACK...");
    if (currentPreset >= 0 && currentPreset < (int) presetManager.getEntries().size()
        && ! presetManager.getEntries()[(size_t) currentPreset].factory)
        menu.addItem (9002, "DELETE CURRENT USER PRESET...");

    juce::Component::SafePointer<CueRackAudioProcessorEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton),
                        [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        if (result == 9001)
            safe->saveNamedPreset();
        else if (result == 9002)
        {
            const auto index = safe->currentPreset;
            juce::NativeMessageBox::showYesNoBox (
                juce::MessageBoxIconType::WarningIcon, "Delete user preset",
                "Delete \"" + safe->presetManager.getEntries()[(size_t) index].name + "\"?",
                safe.getComponent(), juce::ModalCallbackFunction::create ([safe, index] (int yes)
                {
                    if (safe != nullptr && yes == 1 && safe->presetManager.deleteUser (index))
                    {
                        safe->currentPreset = -1;
                        safe->refreshPresetUi();
                        safe->syncToolbar();
                    }
                }));
        }
        else
            safe->loadPreset (result - 1);
    });
}

void CueRackAudioProcessorEditor::loadPreset (int index)
{
    if (! presetManager.load (index))
        return;

    currentPreset = index;
    loadArrangement();
    rebuildTargets();
    applyLayout (false);
    syncToolbar();
    compareStates[(size_t) activeCompareSlot] = processorRef.apvts.copyState();
    processorRef.getUndoManager().clearUndoHistory();
    refreshPresetUi();
}

void CueRackAudioProcessorEditor::selectRelativePreset (int delta)
{
    presetManager.refresh();
    const auto count = (int) presetManager.getEntries().size();
    if (count <= 0)
        return;
    const auto start = currentPreset >= 0 ? currentPreset : 0;
    loadPreset ((start + delta + count) % count);
}

void CueRackAudioProcessorEditor::saveNamedPreset()
{
    static const juce::StringArray categories { "USER", "MIX BUS", "VOCALS", "DRUMS", "BASS",
                                                "SAMPLES", "CREATIVE", "UTILITY" };
    juce::PopupMenu menu;
    for (int i = 0; i < categories.size(); ++i)
        menu.addItem (i + 1, categories[i], true, categories[i] == pendingPresetCategory);

    juce::Component::SafePointer<CueRackAudioProcessorEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetSave),
                        [safe] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;
        safe->pendingPresetCategory = categories[result - 1];
        safe->presetFileChooser = std::make_unique<juce::FileChooser> (
            "Name this CUE rack", cue::RackPresetManager::userDirectory().getChildFile ("MY-CUE-RACK.cuerack"),
            "*.cuerack", true);

        safe->presetFileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                               | juce::FileBrowserComponent::canSelectFiles,
                                               [safe] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr)
                return;
            const auto chosen = chooser.getResult();
            if (chosen != juce::File())
            {
                safe->saveArrangement();
                const auto name = chosen.getFileNameWithoutExtension().replaceCharacter ('-', ' ');
                if (safe->presetManager.saveUser (name, safe->pendingPresetCategory) != juce::File())
                {
                    safe->currentPreset = safe->presetManager.findByName (name);
                    safe->refreshPresetUi();
                    safe->syncToolbar();
                }
            }
            safe->presetFileChooser.reset();
        });
    });
}

void CueRackAudioProcessorEditor::refreshPresetUi()
{
    const auto& entries = presetManager.getEntries();
    if (currentPreset >= 0 && currentPreset < (int) entries.size())
        presetButton.setButtonText (entries[(size_t) currentPreset].category + " / "
                                    + entries[(size_t) currentPreset].name);
    else
    {
        const auto storedName = processorRef.apvts.state.getProperty ("presetName", "CUSTOM").toString();
        presetButton.setButtonText (storedName.isNotEmpty() ? storedName : "CUSTOM");
    }
}

void CueRackAudioProcessorEditor::switchCompareSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeCompareSlot)
        return;

    compareStates[(size_t) activeCompareSlot] = processorRef.apvts.copyState();
    activeCompareSlot = slot;
    if (! compareStates[(size_t) slot].isValid())
        compareStates[(size_t) slot] = compareStates[(size_t) (1 - slot)].createCopy();
    processorRef.apvts.replaceState (compareStates[(size_t) slot].createCopy());
    loadArrangement();
    rebuildTargets();
    applyLayout (false);
    syncToolbar();
    currentPreset = presetManager.findByName (processorRef.apvts.state.getProperty ("presetName").toString());
    refreshPresetUi();
    refreshCompareUi();
}

void CueRackAudioProcessorEditor::copyCompareSlot()
{
    compareStates[(size_t) activeCompareSlot] = processorRef.apvts.copyState();
    compareStates[(size_t) (1 - activeCompareSlot)] = compareStates[(size_t) activeCompareSlot].createCopy();
    refreshCompareUi();
}

void CueRackAudioProcessorEditor::refreshCompareUi()
{
    compareA.setColour (juce::TextButton::buttonColourId,
                        activeCompareSlot == 0 ? cue::colours::cueRed : cue::colours::panel);
    compareA.setColour (juce::TextButton::textColourOffId,
                        activeCompareSlot == 0 ? cue::colours::dark : cue::colours::creamDim);
    compareB.setColour (juce::TextButton::buttonColourId,
                        activeCompareSlot == 1 ? cue::colours::cueRed : cue::colours::panel);
    compareB.setColour (juce::TextButton::textColourOffId,
                        activeCompareSlot == 1 ? cue::colours::dark : cue::colours::creamDim);
    compareCopy.setButtonText (activeCompareSlot == 0 ? "A>B" : "B>A");
}

//==============================================================================
void CueRackAudioProcessorEditor::rebuildTargets()
{
    const auto buildForWidth = [this] (int contentWidth)
    {
        targets.clear();

        const auto boardWidth = juce::jmax (1,
            juce::jmin (kBoardMaxW, contentWidth - kMargin * 2));
        const auto boardX = juce::jmax (kMargin, (contentWidth - boardWidth) / 2);
        const auto halfWidth = juce::jmax (1, (boardWidth - kGap) / 2);

        auto y = kMargin;
        auto rowY = y;
        auto rowHeight = 0;
        bool hasLeftCard = false;

        for (const auto& id : order)
        {
            if (itemFor (id) == nullptr)
                continue;

            const auto height = cardHeight (id);
            if (isWideCard (id))
            {
                if (hasLeftCard)
                {
                    y = rowY + rowHeight + kGap;
                    hasLeftCard = false;
                }

                targets[id] = { boardX, y, boardWidth, height };
                y += height + kGap;
                continue;
            }

            if (! hasLeftCard)
            {
                rowY = y;
                rowHeight = height;
                targets[id] = { boardX, rowY, halfWidth, height };
                hasLeftCard = true;
            }
            else
            {
                rowHeight = juce::jmax (rowHeight, height);
                targets[id] = { boardX + halfWidth + kGap, rowY, halfWidth, height };
                y = rowY + rowHeight + kGap;
                hasLeftCard = false;
            }
        }

        if (hasLeftCard)
            y = rowY + rowHeight + kGap;

        return juce::jmax (1, y - kGap + kMargin);
    };

    // First pass establishes scrollbar need. The second uses JUCE's exact
    // visible width so the right column never disappears under the scrollbar.
    const auto firstWidth = juce::jmax (1, rackViewport.getWidth());
    rackContent.setSize (firstWidth, buildForWidth (firstWidth));
    const auto finalWidth = juce::jmax (1, rackViewport.getMaximumVisibleWidth());
    rackContent.setSize (finalWidth, buildForWidth (finalWidth));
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
            animator.animateComponent (item->panel, it->second, 1.0f, kAnimMs, false, 1.0, 0.0);
        else
            item->panel->setBounds (it->second);
    }

}

//==============================================================================
void CueRackAudioProcessorEditor::updateDragPreview (juce::Point<int> desiredTopLeft,
                                                     cue::ModulePanel& panel)
{
    panel.setTopLeftPosition (desiredTopLeft);

    const auto dragCentreInViewport = rackViewport.getLocalPoint (
        &rackContent, panel.getBounds().getCentre());
    rackViewport.autoScroll (dragCentreInViewport.x, dragCentreInViewport.y, 42, 14);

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
        keepMasterLast();
        publishRackOrder();
        rebuildTargets();
        applyLayout (true);
    }
}

//==============================================================================
void CueRackAudioProcessorEditor::removePanel (const juce::String& id)
{
    auto* item = itemFor (id);
    if (id == "MASTER" || item == nullptr || ! order.contains (id) || order.size() <= 1)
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
    const auto masterIndex = order.indexOf ("MASTER");
    order.insert (masterIndex >= 0 ? masterIndex : order.size(), id);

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
        animator.animateComponent (panel, it->second, 1.0f, kAnimMs, false, 1.0, 0.0);
    }

    applyLayout (true);
    syncToolbar();
    saveArrangement();
}

//==============================================================================
juce::File CueRackAudioProcessorEditor::racksDirectory()
{
    return cue::RackPresetManager::userDirectory();
}

void CueRackAudioProcessorEditor::saveRack()
{
    saveNamedPreset();
}

void CueRackAudioProcessorEditor::loadRackFile (const juce::File& file)
{
    if (auto xml = juce::parseXML (file))
    {
        if (xml->hasTagName (processorRef.apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            cue::migrateState (state);
            processorRef.apvts.replaceState (state);

            loadArrangement();
            rebuildTargets();
            applyLayout (false);
            syncToolbar();
            presetManager.refresh();
            currentPreset = presetManager.findByName (
                processorRef.apvts.state.getProperty ("presetName", file.getFileNameWithoutExtension()).toString());
            refreshPresetUi();
        }
    }
}

void CueRackAudioProcessorEditor::deleteRackFile (const juce::File& file)
{
    file.deleteFile();
    presetManager.refresh();
    currentPreset = -1;
    refreshPresetUi();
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
    for (auto* b : { &updateButton, &themeButton, &presetButton, &presetPrev, &presetNext,
                     &presetSave, &undoButton, &redoButton, &compareCopy })
    {
        b->setColour (juce::TextButton::buttonColourId, cue::colours::panel);
        b->setColour (juce::TextButton::textColourOffId, cue::colours::creamDim);
    }
    refreshCompareUi();
    cueOrb.setBackgroundColour (cue::colours::bg.brighter (cue::isLight() ? 0.06f : 0.10f));
    for (auto* l : { &rackMixLabel, &characterLabel, &motionLabel, &spaceLabel, &finishLabel })
        l->setColour (juce::Label::textColourId, juce::Colour (0xffa8b4c4));
    themeButton.setButtonText (cue::isLight() ? "LIGHT" : "DARK");

    // 3) notify the whole tree (toolbar chips, orb, panels) + repaint
    sendLookAndFeelChange();
    repaint();
}
