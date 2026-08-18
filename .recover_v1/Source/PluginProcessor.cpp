#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
CueRackAudioProcessor::CueRackAudioProcessor()
     : AudioProcessor (BusesProperties()
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

CueRackAudioProcessor::~CueRackAudioProcessor() = default;

//==============================================================================
const juce::String CueRackAudioProcessor::getName() const   { return JucePlugin_Name; }
bool CueRackAudioProcessor::acceptsMidi() const             { return false; }
bool CueRackAudioProcessor::producesMidi() const            { return false; }
bool CueRackAudioProcessor::isMidiEffect() const            { return false; }
double CueRackAudioProcessor::getTailLengthSeconds() const  { return 8.0; }   // delay + reverb tails

int CueRackAudioProcessor::getNumPrograms()                 { return 1; }
int CueRackAudioProcessor::getCurrentProgram()              { return 0; }
void CueRackAudioProcessor::setCurrentProgram (int)         {}
const juce::String CueRackAudioProcessor::getProgramName (int) { return {}; }
void CueRackAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
float CueRackAudioProcessor::pv (const char* paramID) const
{
    if (auto* raw = apvts.getRawParameterValue (paramID))
        return raw->load();
    return 0.0f;
}

void CueRackAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numCh = juce::jmax (1, getTotalNumOutputChannels());
    const juce::dsp::ProcessSpec spec { sampleRate,
                                        (juce::uint32) samplesPerBlock,
                                        (juce::uint32) numCh };

    eq.prepare        (sampleRate, numCh);
    comp.prepare      (spec);
    crusher.prepare   (spec);
    halftime.prepare  (spec);
    amp.prepare       (spec);
    chorusFx.prepare  (spec);
    flangerFx.prepare (spec);
    flangusFx.prepare (spec);
    delay.prepare     (spec);
    reverbFx.prepare  (spec);
    imager.prepare    (sampleRate, numCh);
    limiter.prepare   (spec);
    meterProbe.prepare (sampleRate);

    inGain.reset  (sampleRate, 0.05);
    outGain.reset (sampleRate, 0.05);
    inGain.setCurrentAndTargetValue  (juce::Decibels::decibelsToGain (pv (cue::pid::masterIn)));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pv (cue::pid::masterOut)));

    // lookahead brickwall latency; the limiter keeps its delay running even
    // when bypassed, so this stays constant. (IronStage oversampling adds a
    // fractional sample of phase, deliberately unreported.)
    setLatencySamples (limiter.getLatencySamples());
}

void CueRackAudioProcessor::releaseResources() {}

bool CueRackAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}

void CueRackAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto n = buffer.getNumSamples();
    if (n == 0)
        return;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, n);

    using namespace cue::pid;

    // ---- host transport (tempo + time signature) --------------------------
    double bpm = 120.0, beatsPerBar = 4.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto hostBpm = pos->getBpm())
                bpm = *hostBpm;
            if (auto ts = pos->getTimeSignature())
                beatsPerBar = juce::jmax (1, ts->numerator);
        }

    // ---- input trim -------------------------------------------------------
    inGain.setTargetValue (juce::Decibels::decibelsToGain (pv (masterIn)));
    inGain.applyGain (buffer, n);

    // ---- EQ (550B-style, proportional Q) -----------------------------------
    if (pv (eqOn) > 0.5f)
    {
        const int   freqIdx[4] { (int) pv (eqB1Freq), (int) pv (eqB2Freq),
                                 (int) pv (eqB3Freq), (int) pv (eqB4Freq) };
        const float gains[4]   { pv (eqB1Gain), pv (eqB2Gain), pv (eqB3Gain), pv (eqB4Gain) };
        eq.setParams (freqIdx, gains, pv (eqLfShelf) > 0.5f, pv (eqHfShelf) > 0.5f);
        eq.process (buffer);
    }

    // ---- Compressor (2500-style) -------------------------------------------
    if (pv (compOn) > 0.5f)
    {
        comp.setParams (pv (compThresh), (int) pv (compRatio), (int) pv (compAttack),
                        pv (compRelease), (int) pv (compKnee), (int) pv (compThrust),
                        pv (compType) > 0.5f, pv (compMakeup), pv (compMix) * 0.01f);
        comp.process (buffer);
    }

    // ---- Bit crusher --------------------------------------------------------
    if (pv (crushOn) > 0.5f)
    {
        crusher.setParams (pv (crushBits), (int) pv (crushRate), pv (crushDrive),
                           pv (crushMix) * 0.01f);
        crusher.process (buffer);
    }

    // ---- Halftime ---------------------------------------------------------------
    if (pv (htOn) > 0.5f)
    {
        halftime.setParams (pv (htWindow), pv (htSmooth), (int) pv (htSpeed), pv (htMix) * 0.01f,
                            pv (htSync) > 0.5f, (int) pv (htBars), bpm, beatsPerBar);
        halftime.process (buffer);
    }

    // ---- Guitar amp ---------------------------------------------------------------
    if (pv (ampOn) > 0.5f)
    {
        amp.setParams ((int) pv (ampPreset), pv (ampDrive), pv (ampBass), pv (ampMid),
                       pv (ampTreble), pv (ampLevel), pv (ampMix) * 0.01f);
        amp.process (buffer);
    }

    // ---- Modulation trio ------------------------------------------------------
    if (pv (chOn) > 0.5f)
    {
        chorusFx.setParams (pv (chRate), pv (chDepth) * 0.01f, pv (chDelay),
                            pv (chFeedback) * 0.01f, pv (chMix) * 0.01f);
        chorusFx.process (buffer);
    }

    if (pv (flOn) > 0.5f)
    {
        flangerFx.setParams (pv (flRate), pv (flDepth) * 0.01f,
                             pv (flFeedback) * 0.01f, pv (flMix) * 0.01f);
        flangerFx.process (buffer);
    }

    if (pv (fgOn) > 0.5f)
    {
        flangusFx.setParams (pv (fgRate), pv (fgDepth) * 0.01f,
                             pv (fgSpread) * 0.01f, pv (fgMix) * 0.01f);
        flangusFx.process (buffer);
    }

    // ---- Tape delay -----------------------------------------------------------
    if (pv (dlyOn) > 0.5f)
    {
        delay.setParams (pv (dlyTime), pv (dlySync) > 0.5f, (int) pv (dlyDiv), bpm,
                         pv (dlyFeedback) * 0.01f, pv (dlyTone),
                         pv (dlyPingPong) > 0.5f, pv (dlyMix) * 0.01f);
        delay.process (buffer);
    }

    // ---- Reverb ---------------------------------------------------------------
    if (pv (revOn) > 0.5f)
    {
        reverbFx.setParams (pv (revSize) * 0.01f, pv (revDecay), pv (revDamp) * 0.01f,
                            pv (revPredelay), pv (revWidth) * 0.01f, pv (revMix) * 0.01f);
        reverbFx.process (buffer);
    }

    // ---- Stereo imager ---------------------------------------------------------
    if (pv (imgOn) > 0.5f)
    {
        imager.setParams (pv (imgWidth) * 0.01f, pv (imgBassMono) > 0.5f, pv (imgXover));
        imager.process (buffer);
    }

    // ---- Limiter (delay always runs -> constant host latency) --------------------
    limiter.setParams (pv (limGain), pv (limCeiling), pv (limRelease),
                       pv (limAutoRel) > 0.5f, pv (limTruePeak) > 0.5f);
    if (pv (limOn) > 0.5f)
        limiter.process (buffer);
    else
        limiter.processBypassed (buffer);

    // ---- output trim ---------------------------------------------------------------
    outGain.setTargetValue (juce::Decibels::decibelsToGain (pv (masterOut)));
    outGain.applyGain (buffer, n);

    // ---- mastering meters (final output) -------------------------------------
    meterProbe.process (buffer);

    // feed the ORB + imager scope
    outputLevel.store (buffer.getMagnitude (0, n));

    if (buffer.getNumChannels() > 1)
    {
        auto* l = buffer.getReadPointer (0);
        auto* r = buffer.getReadPointer (1);
        float m = 0.0f, s = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            m = juce::jmax (m, std::abs (l[i] + r[i]) * 0.5f);
            s = juce::jmax (s, std::abs (l[i] - r[i]) * 0.5f);
        }
        midLevel.store (m);
        sideLevel.store (s);
    }
    else
    {
        midLevel.store (buffer.getMagnitude (0, n));
        sideLevel.store (0.0f);
    }
}

//==============================================================================
bool CueRackAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* CueRackAudioProcessor::createEditor()
{
    return new CueRackAudioProcessorEditor (*this);
}

//==============================================================================
void CueRackAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void CueRackAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CueRackAudioProcessor();
}
