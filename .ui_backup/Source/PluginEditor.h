#pragma once

#include "PluginProcessor.h"
#include "UI/CueLookAndFeel.h"
#include "UI/RackToolbar.h"
#include "UI/UpdateChecker.h"
#include "UI/RackPresetManager.h"
#include "UI/Modules/EQPanel.h"
#include "UI/Modules/CompressorPanel.h"
#include "UI/Modules/LimiterPanel.h"
#include "UI/Modules/MasterPanel.h"
#include "UI/VisualizerOrb.h"
#include "UI/Modules/DelayPanel.h"
#include "UI/Modules/ReverbPanel.h"
#include "UI/Modules/CrusherPanel.h"
#include "UI/Modules/ImagerPanel.h"
#include "UI/Modules/ModulationPanels.h"
#include "UI/Modules/HalftimePanel.h"
#include "UI/Modules/AmpPanel.h"

//==============================================================================
// Dynamic rack editor:
//  - free-form resize; panels form a responsive two-column card board, with
//    graph-heavy modules spanning both columns
//  - drag any panel by its header to reorder (live animated preview)
//  - remove panels with the header "x" (module powers off); unused panels
//    live in the bottom toolbar as animated chips — click to restore
//  - whole racks (params + arrangement) can be saved to disk from the
//    toolbar and loaded/deleted from its RACKS section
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
    void timerCallback() override;   // drives message-thread visual animation
    void syncHostStateIfNeeded();

    //==============================================================================
    struct RackItem
    {
        juce::String id;
        cue::ModulePanel* panel;
        const char* powerParam;      // nullptr = visual-only module
        bool defaultHidden;          // starts life in the toolbar
    };

    RackItem* itemFor (const juce::String& id);
    void wirePanel (RackItem&);

    void loadArrangement();
    void saveArrangement();
    void keepMasterLast();
    void publishRackOrder();
    void syncToolbar();

    void rebuildTargets();                       // window bounds -> slot rects
    void applyLayout (bool animate);
    void removePanel (const juce::String& id);
    void restorePanel (const juce::String& id);
    void updateDragPreview (juce::Point<int> desiredTopLeft, cue::ModulePanel&);

    static juce::File racksDirectory();
    void saveRack();
    void loadRackFile (const juce::File&);
    void deleteRackFile (const juce::File&);

    void showPresetMenu();
    void loadPreset (int index);
    void selectRelativePreset (int delta);
    void saveNamedPreset();
    void refreshPresetUi();
    void switchCompareSlot (int slot);
    void copyCompareSlot();
    void refreshCompareUi();

    void checkForUpdates();
    void showUpdateResult (const cue::UpdateChecker::Result&);

    void applyThemeToUi();     // re-skin everything after a theme swap
    void toggleTheme();

    //==============================================================================
    CueRackAudioProcessor& processorRef;
    cue::CueLookAndFeel lookAndFeel;
    std::unique_ptr<juce::Drawable> cueWordmark;

    // Fixed chrome surrounds a vertically scrolling, mixed-width card board.
    juce::Component rackContent;
    juce::Viewport rackViewport;

    cue::EQPanel         eq;
    cue::CompressorPanel comp;
    cue::LimiterPanel    limiter;
    cue::VisualizerOrb   cueOrb;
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
    cue::RackPresetManager presetManager;

    juce::TextButton presetButton { "CLEAN START" };
    juce::TextButton presetPrev { "<" }, presetNext { ">" }, presetSave { "SAVE" };
    juce::TextButton undoButton { "UNDO" }, redoButton { "REDO" };
    juce::TextButton compareA { "A" }, compareB { "B" }, compareCopy { "A>B" };

    juce::ToggleButton rackOnButton { "RACK" };
    juce::Slider rackMix, macroCharacter, macroMotion, macroSpace, macroFinish;
    juce::Label rackMixLabel, characterLabel, motionLabel, spaceLabel, finishLabel;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> rackMixAttachment, characterAttachment, motionAttachment,
                                      spaceAttachment, finishAttachment;
    std::unique_ptr<ButtonAttachment> rackOnAttachment;

    std::unique_ptr<juce::FileChooser> presetFileChooser;
    int currentPreset = -1;
    juce::String pendingPresetCategory { "USER" };

    std::array<juce::ValueTree, 2> compareStates;
    int activeCompareSlot = 0;

    juce::TextButton updateButton { "v" CUERACK_VERSION };
    juce::TextButton themeButton { "DARK" };
    cue::UpdateChecker updateChecker;

    std::vector<RackItem> items;
    juce::StringArray order, hidden;             // visible order + removed set
    std::map<juce::String, juce::Rectangle<int>> targets;
    juce::uint32 seenStateRevision = 0;

    cue::ModulePanel* draggedPanel = nullptr;
    juce::ComponentAnimator animator;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CueRackAudioProcessorEditor)
};
