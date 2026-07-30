#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <BinaryData.h>
#include <limits>

namespace
{
   #if JUCE_WINDOWS
    constexpr auto webBrowserBackend = juce::WebBrowserComponent::Options::Backend::webview2;
   #else
    constexpr auto webBrowserBackend = juce::WebBrowserComponent::Options::Backend::defaultBackend;
   #endif

    juce::StringArray stringArrayFromVar (const juce::var& value)
    {
        juce::StringArray result;
        if (const auto* array = value.getArray())
            for (const auto& item : *array)
                result.add (item.toString());
        return result;
    }

    juce::var stringArrayToVar (const juce::StringArray& strings)
    {
        juce::Array<juce::var> result;
        result.ensureStorageAllocated (strings.size());
        for (const auto& string : strings)
            result.add (string);
        return result;
    }

    std::optional<juce::WebBrowserComponent::Resource> getEmbeddedWebResource (const juce::String& requestedPath)
    {
        const auto path = requestedPath == "/" ? juce::String { "/index.html" }
                                                  : requestedPath.upToFirstOccurrenceOf ("?", false, false);

        const char* data = nullptr;
        int dataSize = 0;
        const char* mimeType = nullptr;

        if (path == "/index.html")
        {
            data = CueRackBinaryData::index_html;
            dataSize = CueRackBinaryData::index_htmlSize;
            mimeType = "text/html";
        }
        else if (path == "/style.css")
        {
            data = CueRackBinaryData::style_css;
            dataSize = CueRackBinaryData::style_cssSize;
            mimeType = "text/css";
        }
        else if (path == "/app.js")
        {
            data = CueRackBinaryData::app_js;
            dataSize = CueRackBinaryData::app_jsSize;
            mimeType = "text/javascript";
        }
        else if (path == "/sortable.min.js")
        {
            data = CueRackBinaryData::sortable_min_js;
            dataSize = CueRackBinaryData::sortable_min_jsSize;
            mimeType = "text/javascript";
        }
        else if (path == "/fonts/ArchivoVariable.ttf")
        {
            data = CueRackBinaryData::ArchivoVariable_ttf;
            dataSize = CueRackBinaryData::ArchivoVariable_ttfSize;
            mimeType = "font/ttf";
        }
        else if (path == "/fonts/ArchivoOFL.txt")
        {
            data = CueRackBinaryData::ArchivoOFL_txt;
            dataSize = CueRackBinaryData::ArchivoOFL_txtSize;
            mimeType = "text/plain";
        }
        else if (path == "/cue_logo.svg")
        {
            data = CueRackBinaryData::cue_logo_svg;
            dataSize = CueRackBinaryData::cue_logo_svgSize;
            mimeType = "image/svg+xml";
        }
        else if (path == "/juce/index.js")
        {
            data = CueRackBinaryData::index_js;
            dataSize = CueRackBinaryData::index_jsSize;
            mimeType = "text/javascript";
        }
        else if (path == "/juce/check_native_interop.js")
        {
            data = CueRackBinaryData::check_native_interop_js;
            dataSize = CueRackBinaryData::check_native_interop_jsSize;
            mimeType = "text/javascript";
        }

        if (data == nullptr || dataSize <= 0)
            return std::nullopt;

        const auto* begin = reinterpret_cast<const std::byte*> (data);
        return juce::WebBrowserComponent::Resource {
            std::vector<std::byte> (begin, begin + dataSize),
            mimeType
        };
    }
}

//==============================================================================
CueRackAudioProcessorEditor::CueRackAudioProcessorEditor (CueRackAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      presetManager (p.apvts),
      webBrowser (juce::WebBrowserComponent::Options()
                    .withBackend (webBrowserBackend)
                    .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2()
                        .withUserDataFolder (juce::File::getSpecialLocation (
                            juce::File::SpecialLocationType::tempDirectory)
                            .getChildFile ("CUE RACK WebView2")))
                    .withNativeIntegrationEnabled()
                    .withKeepPageLoadedWhenBrowserIsHidden()
                    .withOptionsFrom (compThresholdRelay)
                    .withOptionsFrom (compRatioRelay)
                    .withOptionsFrom (compReleaseRelay)
                    .withOptionsFrom (compMakeupRelay)
                    .withOptionsFrom (compMixRelay)
                    .withOptionsFrom (compGainReductionRelay)
                    .withOptionsFrom (compPowerRelay)
                    .withResourceProvider ([] (const auto& url) {
                        return getEmbeddedWebResource (url);
                    })
                    .withEventListener ("frontendReady", [this] (juce::var) {
                        webUiReady = true;
                        connectWebParameterAttachments();
                        forceFullParameterSync = true;
                        forceFullRackSync = true;
                        publishPresetList();
                    })
                    .withEventListener("setParameter", [this](juce::var data) {
                        if (auto* obj = data.getDynamicObject()) {
                            auto id = obj->getProperty("id").toString();
                            auto value = static_cast<float>(obj->getProperty("value"));
                            if (auto* param = processorRef.apvts.getParameter(id)) {
                                const auto hasActiveGesture = activeWebParameterGestures.find (param)
                                                              != activeWebParameterGestures.end();
                                if (! hasActiveGesture)
                                    param->beginChangeGesture();
                                param->setValueNotifyingHost(param->convertTo0to1(value));
                                if (! hasActiveGesture)
                                    param->endChangeGesture();
                            }
                        }
                    })
                    .withEventListener("beginParameterGesture", [this](juce::var data) {
                        if (auto* obj = data.getDynamicObject())
                            if (auto* param = processorRef.apvts.getParameter (
                                    obj->getProperty ("id").toString()))
                                if (activeWebParameterGestures.insert (param).second)
                                    param->beginChangeGesture();
                    })
                    .withEventListener("endParameterGesture", [this](juce::var data) {
                        if (auto* obj = data.getDynamicObject())
                            if (auto* param = processorRef.apvts.getParameter (
                                    obj->getProperty ("id").toString()))
                                if (activeWebParameterGestures.erase (param) != 0)
                                    param->endChangeGesture();
                    })
                    .withEventListener("setRackOrder", [this](juce::var data) {
                        if (auto* obj = data.getDynamicObject())
                            processorRef.setWebRackLayoutFromUi (
                                stringArrayFromVar (obj->getProperty ("dspOrder")),
                                stringArrayFromVar (obj->getProperty ("visibleCards")),
                                stringArrayFromVar (obj->getProperty ("hiddenCards")));
                    })
                    .withEventListener("setEqRange", [this](juce::var data) {
                        if (auto* obj = data.getDynamicObject())
                            processorRef.setWebEqRangeFromUi (
                                (int) obj->getProperty ("range"));
                    })
                    .withEventListener ("resetLoudnessMeasurement", [this] (juce::var) {
                        processorRef.resetLoudnessMeasurement();
                    })
                    .withEventListener ("savePreset", [this] (juce::var data) {
                        auto result = juce::var (new juce::DynamicObject());
                        auto* resultObject = result.getDynamicObject();
                        const auto name = data.getDynamicObject() != nullptr
                                          ? data.getDynamicObject()->getProperty ("name").toString().trim()
                                          : juce::String();
                        const auto file = presetManager.saveUser (name, "USER");
                        resultObject->setProperty ("success", file.existsAsFile());
                        resultObject->setProperty ("name", name);
                        if (file.existsAsFile())
                            resultObject->setProperty ("path", file.getFullPathName());
                        else
                            resultObject->setProperty ("message", "Enter a valid preset name and try again.");

                        webBrowser.emitEventIfBrowserIsVisible ("presetSaveResult", result);
                        publishPresetList();
                    })
                    .withEventListener ("loadPreset", [this] (juce::var data) {
                        if (auto* object = data.getDynamicObject())
                        {
                            const auto index = (int) object->getProperty ("index");
                            if (presetManager.load (index))
                            {
                                processorRef.synchronizeStateAfterUiLoad();
                                forceFullParameterSync = true;
                                forceFullRackSync = true;
                            }
                        }
                    }))
{
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    addAndMakeVisible (webBrowser);

    for (auto* parameter : processorRef.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
        {
            const auto id = ranged->getParameterID();
            // Compressor rotary controls use the same explicit web/APVTS event
            // path as every other knob. Only the power switch remains on the
            // dedicated JUCE toggle relay.
            if (id != cue::pid::compOn)
                webParameters.push_back (ranged);
        }
    }

    lastPublishedParameterValues.assign (webParameters.size(),
                                         std::numeric_limits<float>::quiet_NaN());

    webBrowser.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    setResizable (true, true);
    setResizeLimits (800, 600, 2560, 1600);
    setSize (1240, 860);

    // Start 60Hz real-time DSP telemetry timer
    startTimerHz (60);
}

void CueRackAudioProcessorEditor::connectWebParameterAttachments()
{
    if (compThresholdAttachment != nullptr)
        return;

    auto makeAttachment = [this] (const char* parameterId, juce::WebSliderRelay& relay)
    {
        auto* parameter = processorRef.apvts.getParameter (parameterId);
        jassert (parameter != nullptr);
        return std::make_unique<juce::WebSliderParameterAttachment> (
            *parameter, relay, &processorRef.getUndoManager());
    };

    // Construct only after `frontendReady`. WebSliderParameterAttachment sends
    // an immediate properties/value update from its constructor; constructing
    // earlier makes JUCE evaluate `window.__JUCE__.backend` before the WebView
    // has installed it.
    compThresholdAttachment = makeAttachment (cue::pid::compThresh, compThresholdRelay);
    compRatioAttachment = makeAttachment (cue::pid::compRatio, compRatioRelay);
    compReleaseAttachment = makeAttachment (cue::pid::compRelease, compReleaseRelay);
    compMakeupAttachment = makeAttachment (cue::pid::compMakeup, compMakeupRelay);
    compMixAttachment = makeAttachment (cue::pid::compMix, compMixRelay);

    auto* powerParameter = processorRef.apvts.getParameter (cue::pid::compOn);
    jassert (powerParameter != nullptr);
    compPowerAttachment = std::make_unique<juce::WebToggleButtonParameterAttachment> (
        *powerParameter, compPowerRelay, &processorRef.getUndoManager());
}

CueRackAudioProcessorEditor::~CueRackAudioProcessorEditor()
{
    stopTimer();
    for (auto* parameter : activeWebParameterGestures)
        parameter->endChangeGesture();
    activeWebParameterGestures.clear();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
void CueRackAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0a0d14));
}

void CueRackAudioProcessorEditor::resized()
{
    webBrowser.setBounds (getLocalBounds());
}

void CueRackAudioProcessorEditor::timerCallback()
{
    publishParameterState();
    publishRackState();

    // Read real-time DSP audio telemetry from the processor's audio thread
    const auto meters = processorRef.readMasterMeters();
    const auto measuredCompGr = processorRef.consumeCompGainReductionPeakDb();
    const auto* compOn = processorRef.apvts.getRawParameterValue (cue::pid::compOn);
    const auto compGr = compOn != nullptr && compOn->load (std::memory_order_relaxed) > 0.5f
                          ? measuredCompGr
                          : 0.0f;
    const auto limGr = processorRef.getLimiterGainReductionDb();

    auto telemetry = juce::var (new juce::DynamicObject());
    auto* telemetryObject = telemetry.getDynamicObject();
    telemetryObject->setProperty ("peakL", meters.peakL);
    telemetryObject->setProperty ("peakR", meters.peakR);
    telemetryObject->setProperty ("lufsI", meters.lufsI);
    telemetryObject->setProperty ("lufsM", meters.lufsM);
    telemetryObject->setProperty ("truePeakMax", meters.truePeakMaxDbtp);
    telemetryObject->setProperty ("limGr", limGr);

    // Dedicated native relay for the compressor VU.  This is a one-way meter
    // update on the message thread and avoids routing critical GR telemetry
    // through evaluated/custom JavaScript callbacks.
    if (webUiReady)
        compGainReductionRelay.setValue (compGr);

    // Use JUCE's native event bridge for telemetry as well as parameters.
    // This avoids building/evaluating JavaScript 60 times per second and keeps
    // ordering predictable when the editor is opened or restored by a host.
    if (webUiReady)
        webBrowser.emitEventIfBrowserIsVisible ("audioTelemetry", telemetry);
}

void CueRackAudioProcessorEditor::publishParameterState()
{
    if (! webUiReady || ! webBrowser.isVisible())
        return;

    juce::var changedState (new juce::DynamicObject());
    auto* changedObject = changedState.getDynamicObject();
    auto hasChanges = false;

    for (size_t i = 0; i < webParameters.size(); ++i)
    {
        auto* parameter = webParameters[i];
        const auto plainValue = parameter->convertFrom0to1 (parameter->getValue());

        if (! forceFullParameterSync
            && juce::approximatelyEqual (plainValue, lastPublishedParameterValues[i]))
            continue;

        changedObject->setProperty (parameter->getParameterID(), plainValue);
        lastPublishedParameterValues[i] = plainValue;
        hasChanges = true;
    }

    if (hasChanges)
        webBrowser.emitEventIfBrowserIsVisible ("parameterState", changedState);

    forceFullParameterSync = false;
}

void CueRackAudioProcessorEditor::publishRackState()
{
    if (! webUiReady || ! webBrowser.isVisible())
        return;

    const auto revision = processorRef.getStateRevision();
    if (! forceFullRackSync && hasPublishedRackState
        && revision == lastPublishedRackStateRevision)
        return;

    const auto& state = processorRef.apvts.state;
    const auto hasSavedLayout = (int) state.getProperty ("webUiLayoutVersion", 0) == 1;

    auto payload = juce::var (new juce::DynamicObject());
    auto* object = payload.getDynamicObject();
    object->setProperty ("hasSavedLayout", hasSavedLayout);
    object->setProperty ("eqRange", (int) state.getProperty ("webEqRange", 12));

    if (hasSavedLayout)
    {
        juce::StringArray visibleCards, hiddenCards;
        visibleCards.addTokens (state.getProperty ("webUiOrder").toString(), ",", {});
        hiddenCards.addTokens (state.getProperty ("webUiHidden").toString(), ",", {});
        visibleCards.removeEmptyStrings();
        hiddenCards.removeEmptyStrings();
        object->setProperty ("visibleCards", stringArrayToVar (visibleCards));
        object->setProperty ("hiddenCards", stringArrayToVar (hiddenCards));
    }

    webBrowser.emitEventIfBrowserIsVisible ("rackState", payload);
    lastPublishedRackStateRevision = revision;
    hasPublishedRackState = true;
    forceFullRackSync = false;
}

void CueRackAudioProcessorEditor::publishPresetList()
{
    if (! webUiReady || ! webBrowser.isVisible())
        return;

    juce::Array<juce::var> userPresets;
    const auto& entries = presetManager.getEntries();
    for (int index = 0; index < (int) entries.size(); ++index)
    {
        const auto& entry = entries[(size_t) index];
        if (entry.factory)
            continue;

        auto item = juce::var (new juce::DynamicObject());
        item.getDynamicObject()->setProperty ("index", index);
        item.getDynamicObject()->setProperty ("name", entry.name);
        userPresets.add (item);
    }

    auto payload = juce::var (new juce::DynamicObject());
    payload.getDynamicObject()->setProperty ("presets", juce::var (userPresets));
    webBrowser.emitEventIfBrowserIsVisible ("presetList", payload);
}
