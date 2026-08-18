#pragma once

#include "UI/ModulePanel.h"
#include "UI/VisualizerOrb.h"
#include "Parameters.h"

namespace cue
{
    // The CUE panel: a square plate fully occupied by the ORB.
    class OrbPanel final : public ModulePanel
    {
    public:
        explicit OrbPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "CUE", nullptr, colours::cueWhite)
        {
            addAndMakeVisible (orb);
        }

        VisualizerOrb& getOrb()   { return orb; }

    private:
        VisualizerOrb orb { apvts };

        void layoutContent (juce::Rectangle<int>) override
        {
            // full-bleed below the slim header
            orb.setBounds (getLocalBounds().reduced (6).withTrimmedTop (26));
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrbPanel)
    };
}
