#pragma once

#include "PluginProcessor.h"
#include "UI/CueLookAndFeel.h"
#include "UI/RackPresetManager.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>
#include <unordered_set>
#include <vector>

//==============================================================================
// Native JUCE 8 Editor with Embedded Web View Component & Realtime Telemetry
//==============================================================================
class CueRackAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit CueRackAudioProcessorEditor (CueRackAudioProcessor&);
    ~CueRackAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    void connectWebParameterAttachments();
    void publishParameterState();
    void publishRackState();
    void publishPresetList();

    CueRackAudioProcessor& processorRef;
    cue::CueLookAndFeel lookAndFeel;
    cue::RackPresetManager presetManager;

    // Compressor controls use JUCE's native web-control relays.  The HTML
    // control is responsible only for interaction/rendering; APVTS ownership,
    // gestures, automation and host notification remain native.
    juce::WebSliderRelay compThresholdRelay { "compThresh" };
    juce::WebSliderRelay compRatioRelay     { "compRatio" };
    juce::WebSliderRelay compReleaseRelay   { "compRelease" };
    juce::WebSliderRelay compMakeupRelay    { "compGain" };
    juce::WebSliderRelay compMixRelay       { "compMix" };
    juce::WebSliderRelay compGainReductionRelay { "compGainReductionMeter" };
    juce::WebToggleButtonRelay compPowerRelay { "compPower" };

    // JUCE 8 Native Web View Component
    juce::WebBrowserComponent webBrowser;

    std::unique_ptr<juce::WebSliderParameterAttachment> compThresholdAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> compRatioAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> compReleaseAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> compMakeupAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> compMixAttachment;
    std::unique_ptr<juce::WebToggleButtonParameterAttachment> compPowerAttachment;

    // Polled only from the message-thread timer. This keeps host/APVTS changes
    // visible in the web UI without putting callbacks or work on the audio thread.
    std::vector<juce::RangedAudioParameter*> webParameters;
    std::vector<float> lastPublishedParameterValues;
    std::unordered_set<juce::RangedAudioParameter*> activeWebParameterGestures;
    bool webUiReady = false;
    bool forceFullParameterSync = true;
    bool forceFullRackSync = true;
    bool hasPublishedRackState = false;
    juce::uint32 lastPublishedRackStateRevision = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CueRackAudioProcessorEditor)
};
