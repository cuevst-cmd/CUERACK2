#pragma once

#include "PluginProcessor.h"
#include "UI/CueLookAndFeel.h"
#include "UI/RackToolbar.h"
#include "UI/UpdateChecker.h"
#include "UI/Modules/EQPanel.h"
#include "UI/Modules/CompressorPanel.h"
#include "UI/Modules/LimiterPanel.h"
#include "UI/Modules/MasterPanel.h"
#include "UI/Modules/OrbPanel.h"
#include "UI/Modules/DelayPanel.h"
#include "UI/Modules/ReverbPanel.h"
#include "UI/Modules/CrusherPanel.h"
#include "UI/Modules/ImagerPanel.h"
#include "UI/Modules/ModulationPanels.h"
#include "UI/Modules/HalftimePanel.h"
#include "UI/Modules/AmpPanel.h"

//==============================================================================
// Dynamic rack editor:
//  - free-form resize; panels re-flow into a weighted two-row grid
//  - drag any panel by its header to reorder (live animated preview)
//  - remove panels with the header "x" (module powers off); unused panels
//    live in the bottom toolbar as animated chips — click to restore
//  - whole racks (params + arrangement) can be saved to disk from the
//    toolbar and loaded/deleted from its RACKS section
//  - MASTER is pinned to the bottom-right corner: it is always in circuit,
//    so it is never ordered, hidden, dragged or reflowed with the rest
//  - panel order + hidden set persist inside the plugin state
class CueRackAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit CueRackAudioProcessorEditor (CueRackAudioProcessor&);
    ~CueRackAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;   // feeds the ORB with the output level

    //==============================================================================
    struct RackItem
    {
        juce::String id;
        cue::ModulePanel* panel;
        float weight;
        const char* powerParam;      // nullptr = visual-only module
        bool defaultHidden;          // starts life in the toolbar
        bool pinned;                 // fixed slot: not ordered, hidden or dragged
    };

    RackItem* itemFor (const juce::String& id);
    void wirePanel (RackItem&);

    void loadArrangement();
    void saveArrangement();
    void publishRackOrder();                     // visual order -> the audio thread
    void syncToolbar();

    void rebuildTargets();                       // window bounds -> slot rects
    juce::Rectangle<int> reserveMasterSlot (juce::Rectangle<int>& rackArea, bool twoRows);
    void applyLayout (bool animate);
    void setPowerParam (const char* paramID, bool shouldBeOn);   // with host gestures
    void parkPanel (RackItem&);                  // power off + animate into the toolbar
    void removePanel (const juce::String& id);
    void restorePanel (const juce::String& id);
    void clearRack();                            // park every module at once
    void updateDragPreview (juce::Point<int> desiredTopLeft, cue::ModulePanel&);

    static juce::File racksDirectory();
    void saveRack();
    void loadRackFile (const juce::File&);
    void deleteRackFile (const juce::File&);

    void checkForUpdates();                                  // manual: the header button
    void showUpdateResult (const cue::UpdateChecker::Result&, bool userInitiated);
    void refreshUpdateButton();   // version, or the offer once one is known

    void applyThemeToUi();     // re-skin everything after a theme swap
    void toggleTheme();

    //==============================================================================
    CueRackAudioProcessor& processorRef;
    cue::CueLookAndFeel lookAndFeel;
    std::unique_ptr<juce::Drawable> logo;    // CUE badge, from the embedded SVG

    cue::EQPanel         eq;
    cue::CompressorPanel comp;
    cue::LimiterPanel    limiter;
    cue::OrbPanel        cueOrb;
    cue::MasterPanel     master;
    cue::DelayPanel      delay;
    cue::ReverbPanel     reverb;
    cue::CrusherPanel    crusher;
    cue::ImagerPanel     imager;
    cue::ChorusPanel     chorusPanel;
    cue::FlangerPanel    flangerPanel;
    cue::FlangusPanel    flangusPanel;
    cue::HalftimePanel   halftimePanel;
    cue::AmpPanel        ampPanel;

    cue::RackToolbar toolbar;

    juce::TextButton updateButton { "v" CUERACK_VERSION };
    juce::TextButton themeButton { "DARK" };
    cue::UpdateChecker updateChecker;

    // Set once a check finds something newer, so the offer survives a theme
    // swap and a later check that fails because the machine went offline.
    juce::String offeredVersion;

    std::vector<RackItem> items;
    juce::StringArray order, hidden;             // visible order + removed set
    std::map<juce::String, juce::Rectangle<int>> targets;

    cue::ModulePanel* draggedPanel = nullptr;
    juce::ComponentAnimator animator;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CueRackAudioProcessorEditor)
};
