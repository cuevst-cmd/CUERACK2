#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr const char* audioModuleIds[] { "EQ", "COMP", "CRUSH", "HALF", "AMP", "CHORUS",
                                              "FLANGER", "FLANGUS", "DLY", "VERB", "IMG", "LIM",
                                              "SAT", "MOD" };

    constexpr int legacyAudioModuleCount = 12;

    constexpr const char* webCardIds[] { "eq", "comp", "limiter", "delay", "amp", "drive",
                                          "reverb", "imager", "crusher", "halftime",
                                          "modulation", "master" };

    // Matches the editor's initial visible order followed by its parked modules.
    constexpr int defaultRackRanks[] { 0, 1, 8, 9, 4, 11, 12, 13, 3, 6, 7, 2, 5, 10 };

    juce::StringArray makeCompleteAudioOrder (const juce::StringArray& requestedOrder)
    {
        juce::StringArray completeOrder;

        for (const auto& id : requestedOrder)
            for (const auto* knownId : audioModuleIds)
                if (id == knownId)
                {
                    completeOrder.addIfNotAlreadyThere (id);
                    break;
                }

        for (const auto* knownId : audioModuleIds)
            completeOrder.addIfNotAlreadyThere (knownId);

        return completeOrder;
    }

    bool isCompleteWebLayout (const juce::StringArray& visibleCards,
                              const juce::StringArray& hiddenCards)
    {
        if (visibleCards.size() + hiddenCards.size() != (int) std::size (webCardIds)
            || visibleCards.isEmpty()
            || visibleCards[visibleCards.size() - 1] != "master"
            || hiddenCards.contains ("master"))
            return false;

        for (const auto* knownId : webCardIds)
        {
            const auto occurrences = (visibleCards.contains (knownId) ? 1 : 0)
                                   + (hiddenCards.contains (knownId) ? 1 : 0);
            if (occurrences != 1)
                return false;
        }

        return true;
    }

    bool containsRequiredAudioModulesOnce (const juce::StringArray& order)
    {
        std::array<bool, std::size (audioModuleIds)> seen {};

        for (const auto& id : order)
        {
            for (size_t module = 0; module < std::size (audioModuleIds); ++module)
                if (id == audioModuleIds[module])
                {
                    if (seen[module])
                        return false;

                    seen[module] = true;
                    break;
                }
        }

        // SAT and MOD were appended later. Old native/web states are valid if
        // all legacy modules occur exactly once; makeCompleteAudioOrder()
        // inserts the two new processors at deterministic fallback positions.
        for (int module = 0; module < legacyAudioModuleCount; ++module)
            if (! seen[(size_t) module])
                return false;

        return true;
    }

    juce::uint64 packAudioOrder (const juce::StringArray& completeOrder)
    {
        juce::uint64 packed = 0;

        for (int rank = 0; rank < completeOrder.size(); ++rank)
            for (int module = 0; module < (int) std::size (audioModuleIds); ++module)
                if (completeOrder[rank] == audioModuleIds[module])
                {
                    packed |= (juce::uint64) module << (rank * 4);
                    break;
                }

        return packed;
    }
}

//==============================================================================
CueRackAudioProcessor::CueRackAudioProcessor()
     : AudioProcessor (BusesProperties()
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    setDefaultRackOrder();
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

void CueRackAudioProcessor::setRackOrderFromUi (const juce::StringArray& uiOrder)
{
    const auto completeOrder = makeCompleteAudioOrder (uiOrder);
    packedRackOrder.store (packAudioOrder (completeOrder), std::memory_order_release);
}

void CueRackAudioProcessor::setWebRackLayoutFromUi (const juce::StringArray& dspOrder,
                                                     const juce::StringArray& visibleCards,
                                                     const juce::StringArray& hiddenCards)
{
    if (! isCompleteWebLayout (visibleCards, hiddenCards))
        return;

    const auto completeDspOrder = makeCompleteAudioOrder (dspOrder);
    setRackOrderFromUi (completeDspOrder);
    webRackControlsActive.store (true, std::memory_order_release);

    auto& state = apvts.state;
    const auto dspOrderValue = completeDspOrder.joinIntoString (",");
    const auto visibleValue = visibleCards.joinIntoString (",");
    const auto hiddenValue = hiddenCards.joinIntoString (",");

    const auto changed = state.getProperty ("webDspOrder").toString() != dspOrderValue
                      || state.getProperty ("webUiOrder").toString() != visibleValue
                      || state.getProperty ("webUiHidden").toString() != hiddenValue
                      || (int) state.getProperty ("webUiLayoutVersion", 0) != 1;

    if (! changed)
        return;

    state.setProperty ("webDspOrder", dspOrderValue, nullptr);
    state.setProperty ("webUiOrder", visibleValue, nullptr);
    state.setProperty ("webUiHidden", hiddenValue, nullptr);
    state.setProperty ("webUiLayoutVersion", 1, nullptr);

    stateRevision.fetch_add (1, std::memory_order_release);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void CueRackAudioProcessor::setWebEqRangeFromUi (int rangeDb)
{
    const auto safeRange = rangeDb == 6 ? 6 : 12;
    auto& state = apvts.state;
    if ((int) state.getProperty ("webEqRange", 12) == safeRange)
        return;

    state.setProperty ("webEqRange", safeRange, nullptr);
    stateRevision.fetch_add (1, std::memory_order_release);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void CueRackAudioProcessor::synchronizeStateAfterUiLoad()
{
    restoreRackOrderFromState();
    stateRevision.fetch_add (1, std::memory_order_release);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void CueRackAudioProcessor::setDefaultRackOrder() noexcept
{
    static_assert ((int) (sizeof (defaultRackRanks) / sizeof (defaultRackRanks[0])) == numAudioModules);

    juce::uint64 packed = 0;
    for (int i = 0; i < numAudioModules; ++i)
        packed |= (juce::uint64) i << (defaultRackRanks[i] * 4);

    packedRackOrder.store (packed, std::memory_order_relaxed);
}

void CueRackAudioProcessor::restoreRackOrderFromState()
{
    webRackControlsActive.store (
        (int) apvts.state.getProperty ("webUiLayoutVersion", 0) == 1,
        std::memory_order_release);

    juce::StringArray saved;
    saved.addTokens (apvts.state.getProperty ("webDspOrder", juce::String()).toString(), ",", {});
    saved.removeEmptyStrings();

    if (! containsRequiredAudioModulesOnce (saved))
    {
        saved.clear();
        saved.addTokens (apvts.state.getProperty ("uiOrder", juce::String()).toString(), ",", {});
        saved.addTokens (apvts.state.getProperty ("uiHidden", juce::String()).toString(), ",", {});
        saved.removeEmptyStrings();
    }

    if (containsRequiredAudioModulesOnce (saved))
        setRackOrderFromUi (saved);
    else
        setDefaultRackOrder();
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
    saturation.prepare (spec);
    halftime.prepare  (spec);
    amp.prepare       (spec);
    chorusFx.prepare  (spec);
    flangerFx.prepare (spec);
    flangusFx.prepare (spec);
    modulationChorusFx.prepare (spec);
    modulationFlangerFx.prepare (spec);
    modulationFlangusFx.prepare (spec);
    delay.prepare     (spec);
    reverbFx.prepare  (spec);
    imager.prepare    (sampleRate, numCh);
    limiter.prepare   (spec);
    meterProbe.prepare (sampleRate, samplesPerBlock, numCh);

    inGain.reset  (sampleRate, 0.05);
    outGain.reset (sampleRate, 0.05);
    rackWet.reset (sampleRate, 0.03);
    characterMacro.reset (sampleRate, 0.05);
    motionMacro.reset    (sampleRate, 0.05);
    spaceMacro.reset     (sampleRate, 0.05);
    finishMacro.reset    (sampleRate, 0.05);
    inGain.setCurrentAndTargetValue  (juce::Decibels::decibelsToGain (pv (cue::pid::masterIn)));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pv (cue::pid::masterOut)));
    rackWet.setCurrentAndTargetValue ((pv (cue::pid::rackOn) > 0.5f ? pv (cue::pid::rackMix) : 0.0f) * 0.01f);
    characterMacro.setCurrentAndTargetValue (pv (cue::pid::macroCharacter) * 0.01f);
    motionMacro.setCurrentAndTargetValue    (pv (cue::pid::macroMotion) * 0.01f);
    spaceMacro.setCurrentAndTargetValue     (pv (cue::pid::macroSpace) * 0.01f);
    finishMacro.setCurrentAndTargetValue    (pv (cue::pid::macroFinish) * 0.01f);

    // Lookahead brickwall latency; the limiter keeps its delay running even
    // when bypassed, so this stays constant.  The optical/tube compressor uses
    // zero-latency ADAA, avoiding extra oversampling delay in its parallel path.
    setLatencySamples (limiter.getLatencySamples());

    rackDry.setSize (numCh, juce::jmax (1, samplesPerBlock));
    const auto dryDelayLength = juce::jmax (1, limiter.getLatencySamples());
    for (auto& line : rackDryDelay)
        line.assign ((size_t) dryDelayLength, 0.0f);
    rackDryWrite = 0;

    restoreRackOrderFromState();
}

void CueRackAudioProcessor::releaseResources() {}

bool CueRackAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn != juce::AudioChannelSet::mono() && mainIn != juce::AudioChannelSet::stereo())
        return false;

    return mainIn == mainOut;
}

void CueRackAudioProcessor::processModule (Module module, juce::AudioBuffer<float>& buffer,
                                           double bpm, double beatsPerBar, float character,
                                           float motion, float space, float finish)
{
    using namespace cue::pid;
    switch (module)
    {
        case Module::eq:
        {
            const auto colourGain = 1.0f + 0.18f * character;
            cue::dsp::ApiEQ::Gains gains {};
            for (int band = 0; band < cue::graphic_eq::bandCount; ++band)
                gains[(size_t) band] = pv (cue::graphic_eq::gainParameterIds[(size_t) band])
                                       * colourGain;

            eq.setParams (gains);
            eq.setEnabled (pv (eqOn) > 0.5f);
            eq.process (buffer);
            break;
        }

        case Module::comp:
            comp.setParams (pv (compThresh) - 3.0f * finish, (int) pv (compRatio),
                            (int) pv (compAttack), pv (compRelease), (int) pv (compKnee),
                            (int) pv (compThrust), pv (compType) > 0.5f,
                            pv (compMakeup) + 1.5f * character + 1.0f * finish,
                            pv (compMix) * 0.01f);
            comp.setEnabled (pv (compOn) > 0.5f);
            comp.process (buffer);
            break;

        case Module::crusher:
            if (pv (crushOn) > 0.5f)
            {
                crusher.setParams (juce::jmax (1.0f, pv (crushBits) - 4.0f * character),
                                   (int) pv (crushRate), pv (crushDrive) + 12.0f * character,
                                   pv (crushMix) * 0.01f, (int) pv (crushMode));
                crusher.process (buffer);
            }
            break;

        case Module::saturation:
            if (pv (satOn) > 0.5f)
            {
                saturation.setParams (juce::jlimit (0.0f, 24.0f,
                                                     pv (satDrive) + 8.0f * character),
                                      pv (satTone), (int) pv (satMode), pv (satMix) * 0.01f);
                saturation.process (buffer);
            }
            break;

        case Module::halftime:
            if (pv (htOn) > 0.5f)
            {
                halftime.setParams (pv (htWindow), pv (htSmooth), (int) pv (htSpeed),
                                    juce::jlimit (0.0f, 1.0f, pv (htMix) * 0.01f + 0.15f * motion),
                                    pv (htSync) > 0.5f, (int) pv (htBars), bpm, beatsPerBar);
                halftime.process (buffer);
            }
            break;

        case Module::amp:
            if (pv (ampOn) > 0.5f)
            {
                amp.setParams ((int) pv (ampPreset), pv (ampDrive) + 12.0f * character,
                               pv (ampBass), pv (ampMid), pv (ampTreble), pv (ampLevel),
                               pv (ampMix) * 0.01f);
                amp.process (buffer);
            }
            break;

        case Module::chorus:
            if (! webRackControlsActive.load (std::memory_order_relaxed)
                && pv (chOn) > 0.5f)
            {
                chorusFx.setParams (pv (chRate) * (1.0f + 0.5f * motion),
                                    juce::jlimit (0.0f, 1.0f, pv (chDepth) * 0.01f + 0.35f * motion),
                                    pv (chDelay), pv (chFeedback) * 0.01f,
                                    juce::jlimit (0.0f, 1.0f, pv (chMix) * 0.01f + 0.15f * motion));
                chorusFx.process (buffer);
            }
            break;

        case Module::flanger:
            if (! webRackControlsActive.load (std::memory_order_relaxed)
                && pv (flOn) > 0.5f)
            {
                flangerFx.setParams (pv (flRate) * (1.0f + 0.5f * motion),
                                     juce::jlimit (0.0f, 1.0f, pv (flDepth) * 0.01f + 0.30f * motion),
                                     pv (flFeedback) * 0.01f,
                                     juce::jlimit (0.0f, 1.0f, pv (flMix) * 0.01f + 0.15f * motion));
                flangerFx.process (buffer);
            }
            break;

        case Module::flangus:
            if (! webRackControlsActive.load (std::memory_order_relaxed)
                && pv (fgOn) > 0.5f)
            {
                flangusFx.setParams (pv (fgRate) * (1.0f + 0.5f * motion),
                                     juce::jlimit (0.0f, 1.0f, pv (fgDepth) * 0.01f + 0.30f * motion),
                                     juce::jlimit (0.0f, 1.0f, pv (fgSpread) * 0.01f + 0.20f * motion),
                                     juce::jlimit (0.0f, 1.0f, pv (fgMix) * 0.01f + 0.15f * motion));
                flangusFx.process (buffer);
            }
            break;

        case Module::modulation:
            if (pv (modOn) > 0.5f)
            {
                const auto rate = pv (modRate) * (1.0f + 0.5f * motion);
                const auto depth = juce::jlimit (0.0f, 1.0f,
                                                 pv (modDepth) * 0.01f + 0.30f * motion);
                const auto feedback = juce::jlimit (-0.95f, 0.95f,
                                                    pv (modFeedback) * 0.01f);
                const auto wetMix = juce::jlimit (0.0f, 1.0f,
                                                  pv (modMix) * 0.01f + 0.15f * motion);

                if (pv (modChorusOn) > 0.5f)
                {
                    modulationChorusFx.setParams (rate, depth, 18.0f, feedback, wetMix);
                    modulationChorusFx.process (buffer);
                }

                if (pv (modFlangerOn) > 0.5f)
                {
                    modulationFlangerFx.setParams (rate, depth, feedback, wetMix);
                    modulationFlangerFx.process (buffer);
                }

                if (pv (modFlangusOn) > 0.5f)
                {
                    const auto spread = juce::jlimit (0.0f, 1.0f,
                                                     (pv (modFeedback) + 95.0f) / 190.0f);
                    modulationFlangusFx.setParams (rate, depth, spread, wetMix);
                    modulationFlangusFx.process (buffer);
                }
            }
            break;

        case Module::delay:
            if (pv (dlyOn) > 0.5f)
            {
                delay.setParams (pv (dlyTime), pv (dlySync) > 0.5f, (int) pv (dlyDiv), bpm,
                                 juce::jlimit (0.0f, 0.97f, pv (dlyFeedback) * 0.01f + 0.22f * space),
                                 pv (dlyTone), pv (dlyPingPong) > 0.5f,
                                 juce::jlimit (0.0f, 1.0f, pv (dlyMix) * 0.01f + 0.18f * space));
                delay.process (buffer);
            }
            break;

        case Module::reverb:
            if (pv (revOn) > 0.5f)
            {
                reverbFx.setParams (juce::jlimit (0.0f, 1.0f, pv (revSize) * 0.01f + 0.25f * space),
                                    juce::jlimit (0.1f, 15.0f, pv (revDecay) * (1.0f + 1.25f * space)),
                                    pv (revDamp) * 0.01f, pv (revPredelay), pv (revWidth) * 0.01f,
                                    juce::jlimit (0.0f, 1.0f, pv (revMix) * 0.01f + 0.20f * space),
                                    (int) pv (revMode));
                reverbFx.process (buffer);
            }
            break;

        case Module::imager:
            if (pv (imgOn) > 0.5f)
            {
                imager.setParams (juce::jlimit (0.0f, 2.0f, pv (imgWidth) * 0.01f + 0.25f * finish),
                                  pv (imgBassMono) > 0.5f, pv (imgXover), pv (imgPan) * 0.01f);
                imager.process (buffer);
            }
            break;

        case Module::limiter:
            limiter.setParams (juce::jlimit (0.0f, 24.0f, pv (limGain) + 3.0f * finish + 1.0f * character),
                               pv (limCeiling), pv (limRelease), pv (limAutoRel) > 0.5f,
                               pv (limTruePeak) > 0.5f);
            if (pv (limOn) > 0.5f)
                limiter.process (buffer);
            else
                limiter.processBypassed (buffer);
            break;

        case Module::count:
            break;
    }
}

void CueRackAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto n = buffer.getNumSamples();
    if (n == 0)
        return;

    const auto numInputCh = getTotalNumInputChannels();
    const auto numOutputCh = getTotalNumOutputChannels();

    for (auto i = numInputCh; i < numOutputCh; ++i)
        buffer.clear (i, 0, n);

    if (numInputCh == 1 && numOutputCh >= 2)
        buffer.copyFrom (1, 0, buffer.getReadPointer (0), n);

    // Original input is retained for the latency-compensated global Mix/Bypass.
    rackDry.makeCopyOf (buffer, true);

    double bpm = 120.0, beatsPerBar = 4.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto hostBpm = pos->getBpm())
                bpm = *hostBpm;
            if (auto ts = pos->getTimeSignature())
                beatsPerBar = juce::jmax (1, ts->numerator);
        }

    using namespace cue::pid;
    inGain.setTargetValue (juce::Decibels::decibelsToGain (pv (masterIn)));
    inGain.applyGain (buffer, n);

    characterMacro.setTargetValue (pv (macroCharacter) * 0.01f);
    motionMacro.setTargetValue    (pv (macroMotion) * 0.01f);
    spaceMacro.setTargetValue     (pv (macroSpace) * 0.01f);
    finishMacro.setTargetValue    (pv (macroFinish) * 0.01f);
    const auto character = characterMacro.skip (n);
    const auto motion    = motionMacro.skip (n);
    const auto space     = spaceMacro.skip (n);
    const auto finish    = finishMacro.skip (n);

    // One acquire gives this block a coherent route with no locks, allocation,
    // sorting, or possibility of observing a half-published drag update.
    const auto orderSnapshot = packedRackOrder.load (std::memory_order_acquire);
    for (int rank = 0; rank < numAudioModules; ++rank)
    {
        const auto module = (int) ((orderSnapshot >> (rank * 4)) & 0x0f);
        if (module < numAudioModules)
            processModule ((Module) module, buffer, bpm, beatsPerBar,
                           character, motion, space, finish);
    }

    // Delay the dry path by the rack's constant limiter latency, then crossfade.
    const auto nCh = juce::jmin (2, buffer.getNumChannels());
    const auto delayLen = (int) rackDryDelay[0].size();
    if (delayLen > 0)
    {
        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < nCh; ++ch)
            {
                auto* dry = rackDry.getWritePointer (ch);
                const auto delayed = rackDryDelay[(size_t) ch][(size_t) rackDryWrite];
                rackDryDelay[(size_t) ch][(size_t) rackDryWrite] = dry[i];
                dry[i] = delayed;
            }
            rackDryWrite = (rackDryWrite + 1) % delayLen;
        }
    }

    rackWet.setTargetValue ((pv (rackOn) > 0.5f ? pv (rackMix) : 0.0f) * 0.01f);
    for (int ch = 0; ch < nCh; ++ch)
    {
        auto* wet = buffer.getWritePointer (ch);
        const auto* dry = rackDry.getReadPointer (ch);
        auto wetMix = rackWet;
        for (int i = 0; i < n; ++i)
        {
            const auto m = wetMix.getNextValue();
            wet[i] = dry[i] + (wet[i] - dry[i]) * m;
        }
        if (ch == nCh - 1)
            rackWet = wetMix;
    }

    // ---- output trim ---------------------------------------------------------------
    outGain.setTargetValue (juce::Decibels::decibelsToGain (pv (masterOut)));
    outGain.applyGain (buffer, n);

    // ---- mastering meters (final output) -------------------------------------
    meterProbe.process (buffer);

    // Feed the ORB with a lock-free peak hold. The editor polls at 30 Hz, so a
    // plain per-block store can overwrite short drum transients before the UI
    // sees them. exchange() in getOutputLevel() consumes this held maximum.
    const auto blockPeak = buffer.getMagnitude (0, n);
    auto heldPeak = outputLevel.load (std::memory_order_relaxed);
    while (blockPeak > heldPeak
           && ! outputLevel.compare_exchange_weak (heldPeak, blockPeak,
                                                    std::memory_order_relaxed,
                                                    std::memory_order_relaxed))
    {
    }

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
        {
            auto state = juce::ValueTree::fromXml (*xml);
            cue::migrateState (state);
            apvts.replaceState (state);
            restoreRackOrderFromState();
            stateRevision.fetch_add (1, std::memory_order_release);
        }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CueRackAudioProcessor();
}
