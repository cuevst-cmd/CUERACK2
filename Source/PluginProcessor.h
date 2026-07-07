#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "DSP/ApiEQ.h"
#include "DSP/ApiCompressor.h"
#include "DSP/ApiLimiter.h"
#include "DSP/CueDelay.h"
#include "DSP/CueReverb.h"
#include "DSP/CueCrusher.h"
#include "DSP/CueImager.h"
#include "DSP/CueModulation.h"
#include "DSP/CueHalftime.h"
#include "DSP/CueAmp.h"
#include "DSP/MeterProbe.h"

//==============================================================================
class CueRackAudioProcessor final : public juce::AudioProcessor
{
public:
    //==============================================================================
    CueRackAudioProcessor();
    ~CueRackAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // UI hooks
    float getOutputLevel() const            { return outputLevel.load(); }
    float getCompGainReductionDb() const    { return comp.getGainReductionDb(); }
    float getLimiterGainReductionDb() const { return limiter.getGainReductionDb(); }
    int   getLimiterNumBands() const        { return limiter.getNumBands(); }
    float getLimiterBandGRDb (int b) const  { return limiter.getBandGainReductionDb (b); }
    float getMidLevel() const               { return midLevel.load(); }
    float getSideLevel() const              { return sideLevel.load(); }
    cue::dsp::MasterMeters readMasterMeters()   { return meterProbe.read(); }
    void resetIntegratedLoudness()              { meterProbe.resetIntegrated(); }

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "PARAMS", cue::createParameterLayout() };

private:
    //==============================================================================
    float pv (const char* paramID) const;   // current plain parameter value

    // Chain: IN > EQ > COMP > CRUSH > CHORUS > FLANGER > FLANGUS
    //        > TAPE DELAY > REVERB > IMAGER > LIMITER > OUT
    cue::dsp::ApiEQ         eq;
    cue::dsp::ApiCompressor comp;
    cue::dsp::CueCrusher    crusher;
    cue::dsp::CueHalftime   halftime;
    cue::dsp::CueAmp        amp;
    cue::dsp::CueChorus     chorusFx;
    cue::dsp::CueFlanger    flangerFx;
    cue::dsp::CueFlangus    flangusFx;
    cue::dsp::CueDelay      delay;
    cue::dsp::CueReverb     reverbFx;
    cue::dsp::CueImager     imager;
    cue::dsp::ApiLimiter    limiter;
    cue::dsp::MeterProbe    meterProbe;

    juce::SmoothedValue<float> inGain, outGain;
    std::atomic<float> outputLevel { 0.0f }, midLevel { 0.0f }, sideLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CueRackAudioProcessor)
};
