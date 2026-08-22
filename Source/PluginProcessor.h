#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "DSP/ApiEQ.h"
#include "DSP/ApiCompressor.h"
#include "DSP/ApiLimiter.h"
#include "DSP/CueDelay.h"
#include "DSP/CueReverb.h"
#include "DSP/CueCrusher.h"
#include "DSP/CueSaturation.h"
#include "DSP/CueImager.h"
#include "DSP/CueModulation.h"
#include "DSP/CueHalftime.h"
#include "DSP/CueAmp.h"
#include "DSP/MeterProbe.h"
#include <array>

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
    float getOutputLevel()                  { return outputLevel.exchange (0.0f, std::memory_order_relaxed); }
    float getCompGainReductionDb() const    { return comp.getGainReductionDb(); }
    float consumeCompGainReductionPeakDb() { return comp.consumeGainReductionPeakDb(); }
    float getLimiterGainReductionDb() const { return limiter.getGainReductionDb(); }
    int   getLimiterNumBands() const        { return limiter.getNumBands(); }
    float getLimiterBandGRDb (int b) const  { return limiter.getBandGainReductionDb (b); }
    float getMidLevel() const               { return midLevel.load(); }
    float getSideLevel() const              { return sideLevel.load(); }
    cue::dsp::MasterMeters readMasterMeters()   { return meterProbe.read(); }
    // Panel RST: clears integrated loudness and the true-peak hold. Momentary,
    // short-term and correlation keep running — resetting the K-weighting
    // filter state mid-signal would put a transient into both readouts.
    void resetLoudnessMeasurement()             { meterProbe.requestLoudnessReset(); }

    // UI thread: publish a validated visual rack order to the audio thread.
    // Fixed-size atomics avoid locks, allocation, and ValueTree access in processBlock().
    void setRackOrderFromUi (const juce::StringArray& order);
    juce::uint32 getStateRevision() const noexcept
    {
        return stateRevision.load (std::memory_order_acquire);
    }

    juce::UndoManager& getUndoManager() noexcept { return undoManager; }

    //==============================================================================
    juce::UndoManager undoManager { 30000, 50 };
    juce::AudioProcessorValueTreeState apvts { *this, &undoManager, "PARAMS", cue::createParameterLayout() };

private:
    //==============================================================================
    float pv (const char* paramID) const;   // current plain parameter value

    // Constant end-to-end delay of the rack. Every contributor keeps its delay
    // running when its module is off, so this never changes after prepare().
    int rackLatencySamples() const noexcept
    {
        return limiter.getLatencySamples()
             + amp.getLatencySamples()
             + saturation.getLatencySamples()
             + crusher.getLatencySamples();
    }

    enum class Module : int
    {
        eq, comp, crusher, halftime, amp, chorus, flanger, flangus,
        delay, reverb, imager, limiter, saturation, modulation,
        count
    };

    static constexpr int numAudioModules = (int) Module::count;
    void processModule (Module, juce::AudioBuffer<float>&, double bpm, double beatsPerBar,
                        float character, float motion, float space, float finish);
    void setDefaultRackOrder() noexcept;
    void restoreRackOrderFromState();

    // The complete serial chain is packed into one atomic word. The message
    // thread publishes one coherent order and the audio thread loads it once.
    cue::dsp::ApiEQ         eq;
    cue::dsp::OptoTubeCompressor comp;
    cue::dsp::CueCrusher    crusher;
    cue::dsp::CueSaturation saturation;
    cue::dsp::CueHalftime   halftime;
    cue::dsp::CueAmp        amp;
    cue::dsp::CueChorus     chorusFx;
    cue::dsp::CueFlanger    flangerFx;
    cue::dsp::CueFlangus    flangusFx;
    cue::dsp::CueChorus     modulationChorusFx;
    cue::dsp::CueFlanger    modulationFlangerFx;
    cue::dsp::CueFlangus    modulationFlangusFx;
    cue::dsp::CueDelay      delay;
    cue::dsp::CueReverb     reverbFx;
    cue::dsp::CueImager     imager;
    cue::dsp::ApiLimiter    limiter;
    cue::dsp::MeterProbe    meterProbe;

    juce::SmoothedValue<float> inGain, outGain, rackWet;
    juce::SmoothedValue<float> characterMacro, motionMacro, spaceMacro, finishMacro;
    juce::AudioBuffer<float> rackDry;
    std::array<std::vector<float>, 2> rackDryDelay;
    int rackDryWrite = 0;

    std::atomic<juce::uint64> packedRackOrder { 0 };
    std::atomic<juce::uint32> stateRevision { 0 };
    std::atomic<float> outputLevel { 0.0f }, midLevel { 0.0f }, sideLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CueRackAudioProcessor)
};
