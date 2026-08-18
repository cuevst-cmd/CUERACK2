#pragma once

#include <array>
#include <atomic>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "CueLookAndFeel.h"

namespace cue
{
    // A display-only signal-flow patch bay. Route changes and animation are
    // owned by the message thread; the cached raw pointers are read only to
    // dim bypassed stages. No APVTS callbacks or audio-thread work are used.
    class RackPatchBay final : public juce::Component
    {
    public:
        struct Stage
        {
            juce::String id;
            juce::Colour accent;
            std::atomic<float>* power = nullptr;
            bool inlineSignal = true;
        };

        RackPatchBay();

        void setStages (std::vector<Stage>);
        void setFlow (const juce::StringArray& visibleOrder,
                      const juce::StringArray& completeOrder);
        void setRowPositions (const juce::StringArray& visibleOrder,
                              const std::vector<float>& rowCentres);
        void setScrollOffset (float contentY);

        // Called by the editor's existing 30 Hz message-thread timer. The
        // output level is shared with the orb/amp instead of consuming it again.
        void tick (float outputLevel, bool rackEnabled, float rackMix01) noexcept;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        static constexpr int maxStages = 14;
        static constexpr int maxCables = maxStages * 2 + 1;

        struct StageGeometry
        {
            juce::Rectangle<float> plate;
            juce::Point<float> inputJack;
            juce::Point<float> outputJack;
            bool visible = false;
            bool monitorTap = false;
        };

        struct Cable
        {
            juce::Path path;
            juce::Colour colour;
            juce::Point<float> start, control1, control2, end;
        };

        int findStage (const juce::String&) const noexcept;
        bool isStagePowered (int index) const noexcept;
        static juce::Point<float> pointOnCable (const Cable&, float t) noexcept;
        void refreshEffectiveFlow();
        void rebuildGeometry();
        void drawJack (juce::Graphics&, juce::Point<float>, juce::Colour,
                       float alpha, bool connected) const;

        std::array<Stage, maxStages> stages;
        std::array<StageGeometry, maxStages> stageGeometry;
        std::array<int, maxStages> visibleFlowIndices {};
        std::array<int, maxStages> hiddenFlowIndices {};
        std::array<int, maxStages> flowIndices {};
        std::array<float, maxStages> rowCentres {};
        std::array<juce::String, maxStages> orderLabels;
        std::array<Cable, maxCables> cables;
        int stageCount = 0;
        int visibleFlowCount = 0;
        int hiddenFlowCount = 0;
        int flowCount = 0;
        int cableCount = 0;
        float scrollOffset = 0.0f;

        juce::Point<float> inputJack, outputJack;

        double lastTickMs = 0.0;
        float animationPhase = 0.0f;
        float smoothedLevel = 0.0f;
        float smoothedRackAmount = 1.0f;
        float rewireEnergy = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackPatchBay)
    };
}
