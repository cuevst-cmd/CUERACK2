#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "CueLookAndFeel.h"

namespace cue
{
    // ========================================================================
    // RackToolbar — the strip along the bottom of the rack.
    //
    // Left:  every unused (removed) module as a chip with a small animated
    //        icon; clicking a chip restores that panel to the rack.
    // Right: saved racks — a SAVE chip snapshots the whole plugin state
    //        (parameters + arrangement) to disk; rack chips load on click,
    //        right-click to delete. A CLEAR chip parks every module at once,
    //        leaving an empty rack (MASTER is pinned and stays).
    // ========================================================================
    class RackToolbar final : public juce::Component,
                              private juce::Timer
    {
    public:
        struct ModuleEntry
        {
            juce::String id;
            juce::Colour colour;
        };

        RackToolbar();
        ~RackToolbar() override;   // defined in the .cpp (chip types complete there)

        std::function<void (const juce::String&)> onRestorePanel;
        std::function<void()> onClearRack;
        std::function<void()> onSaveRack;
        std::function<void (const juce::File&)> onLoadRack;
        std::function<void (const juce::File&)> onDeleteRack;

        void setUnusedPanels (const std::vector<ModuleEntry>& entries);
        void setRackFiles (const juce::Array<juce::File>& files);

        void paint (juce::Graphics&) override;
        void resized() override;

        static void drawModuleIcon (juce::Graphics&, const juce::String& id,
                                    juce::Rectangle<float> area, float phase,
                                    juce::Colour colour);

    private:
        void timerCallback() override;

        //==================================================================
        class ModuleChip;
        class RackChip;
        class SaveChip;
        class ClearChip;

        juce::OwnedArray<ModuleChip> moduleChips;
        juce::OwnedArray<RackChip> rackChips;
        std::unique_ptr<SaveChip> saveChip;
        std::unique_ptr<ClearChip> clearChip;

        float phase = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackToolbar)
    };
}
