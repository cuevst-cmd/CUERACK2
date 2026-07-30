#include "RackPresetManager.h"
#include "Parameters.h"
#include <algorithm>

namespace cue
{
namespace
{
    using S = RackPresetManager::Setting;

    const std::vector<RackPresetManager::FactoryDefinition>& factoryDefinitions()
    {
        using namespace pid;
        static const std::vector<RackPresetManager::FactoryDefinition> defs
        {
            { "CUE MIX GLUE", "MIX BUS", { "EQ", "COMP", "IMG", "LIM", "CUE", "MASTER" },
              { { eqOn, 1 }, { graphic_eq::gain125Id, 0.5f }, { graphic_eq::gain500Id, -0.5f },
                { graphic_eq::gain4kId, 0.5f }, { graphic_eq::gain16kId, 1.0f },
                { compOn, 1 }, { compThresh, -12 }, { compRatio, 1 }, { compAttack, 5 }, { compRelease, 0.3f },
                { compKnee, 2 }, { compThrust, 1 }, { compMakeup, 1.0f }, { compMix, 80 },
                { imgOn, 1 }, { imgWidth, 112 }, { imgBassMono, 1 }, { imgXover, 120 },
                { limOn, 1 }, { limGain, 1.0f }, { limCeiling, -0.8f }, { macroCharacter, 18 }, { macroFinish, 28 } } },

            { "VOCAL FRONT", "VOCALS", { "EQ", "COMP", "DLY", "VERB", "LIM", "CUE", "MASTER" },
              { { eqOn, 1 }, { graphic_eq::gain125Id, -0.5f }, { graphic_eq::gain250Id, -2.0f },
                { graphic_eq::gain4kId, 1.5f }, { graphic_eq::gain16kId, 2.0f },
                { compOn, 1 }, { compThresh, -18 }, { compRatio, 2 }, { compAttack, 4 }, { compRelease, 0.22f },
                { compKnee, 2 }, { compThrust, 1 }, { compMakeup, 2.0f }, { compMix, 90 },
                { dlyOn, 1 }, { dlySync, 1 }, { dlyDiv, 5 }, { dlyFeedback, 18 }, { dlyTone, 4800 }, { dlyMix, 9 },
                { revOn, 1 }, { revMode, 1 }, { revSize, 38 }, { revDecay, 1.6f }, { revPredelay, 42 }, { revDamp, 62 }, { revMix, 11 },
                { limOn, 1 }, { limGain, 0.5f }, { limCeiling, -0.8f }, { macroSpace, 12 }, { macroFinish, 22 } } },

            { "DRUM KNOCK", "DRUMS", { "EQ", "COMP", "CRUSH", "LIM", "CUE", "MASTER" },
              { { eqOn, 1 }, { graphic_eq::gain125Id, 2.0f }, { graphic_eq::gain500Id, -1.0f },
                { graphic_eq::gain2kId, 1.5f }, { graphic_eq::gain8kId, 0.5f },
                { compOn, 1 }, { compThresh, -14 }, { compRatio, 3 }, { compAttack, 5 }, { compRelease, 0.12f },
                { compKnee, 1 }, { compThrust, 2 }, { compMakeup, 2.0f }, { compMix, 72 },
                { crushOn, 1 }, { crushBits, 14 }, { crushRate, 1 }, { crushDrive, 4 }, { crushMix, 16 },
                { limOn, 1 }, { limGain, 1.5f }, { limCeiling, -0.5f }, { macroCharacter, 32 }, { macroFinish, 25 } } },

            { "808 CONTROL", "BASS", { "EQ", "AMP", "COMP", "IMG", "LIM", "CUE", "MASTER" },
              { { eqOn, 1 }, { graphic_eq::gain63Id, 1.5f }, { graphic_eq::gain250Id, -1.0f },
                { ampOn, 1 }, { ampPreset, 2 }, { ampDrive, 7 }, { ampBass, 1.5f }, { ampMid, -1.5f },
                { ampTreble, -2 }, { ampLevel, -2 }, { ampMix, 22 },
                { compOn, 1 }, { compThresh, -10 }, { compRatio, 2 }, { compAttack, 4 }, { compRelease, 0.18f },
                { compThrust, 2 }, { compMix, 75 }, { imgOn, 1 }, { imgWidth, 100 }, { imgBassMono, 1 }, { imgXover, 150 },
                { limOn, 1 }, { limGain, 1 }, { limCeiling, -0.8f }, { macroCharacter, 25 }, { macroFinish, 24 } } },

            { "SAMPLE DUST", "SAMPLES", { "CRUSH", "DLY", "VERB", "EQ", "CUE", "MASTER" },
              { { crushOn, 1 }, { crushBits, 10 }, { crushRate, 3 }, { crushDrive, 5 }, { crushMix, 34 },
                { dlyOn, 1 }, { dlySync, 1 }, { dlyDiv, 7 }, { dlyFeedback, 28 }, { dlyTone, 3200 }, { dlyMix, 18 },
                { revOn, 1 }, { revMode, 1 }, { revSize, 32 }, { revDecay, 1.2f }, { revDamp, 72 }, { revWidth, 82 }, { revMix, 13 },
                { eqOn, 1 }, { graphic_eq::gain250Id, -1 }, { graphic_eq::gain8kId, -2 },
                { macroCharacter, 38 }, { macroSpace, 16 } } },

            { "HALF CLOUD", "CREATIVE", { "HALF", "MOD", "DLY", "VERB", "IMG", "CUE", "MASTER" },
              { { htOn, 1 }, { htSpeed, 0 }, { htSync, 1 }, { htBars, 1 }, { htSmooth, 36 }, { htMix, 82 },
                { modOn, 1 }, { modChorusOn, 1 }, { modFlangerOn, 0 }, { modFlangusOn, 0 },
                { modRate, 0.28f }, { modDepth, 42 }, { modMix, 24 },
                { dlyOn, 1 }, { dlySync, 1 }, { dlyDiv, 6 }, { dlyFeedback, 36 }, { dlyTone, 4200 }, { dlyMix, 22 },
                { revOn, 1 }, { revMode, 2 }, { revSize, 72 }, { revDecay, 5.5f }, { revDamp, 58 }, { revWidth, 100 }, { revMix, 30 },
                { imgOn, 1 }, { imgWidth, 128 }, { macroMotion, 18 }, { macroSpace, 34 } } },

            { "WIDE MOTION", "CREATIVE", { "MOD", "DLY", "IMG", "CUE", "MASTER" },
              { { modOn, 1 }, { modChorusOn, 1 }, { modFlangerOn, 0 }, { modFlangusOn, 1 },
                { modRate, 0.45f }, { modDepth, 38 }, { modFeedback, 40 }, { modMix, 28 },
                { dlyOn, 1 }, { dlySync, 1 }, { dlyDiv, 7 }, { dlyFeedback, 22 }, { dlyPingPong, 1 }, { dlyMix, 14 },
                { imgOn, 1 }, { imgWidth, 142 }, { imgBassMono, 1 }, { imgXover, 130 },
                { macroMotion, 28 }, { macroSpace, 12 }, { macroFinish, 12 } } },

            { "CLEAN START", "UTILITY", { "EQ", "COMP", "DLY", "VERB", "IMG", "LIM", "CUE", "MASTER" },
              { { eqOn, 1 }, { compOn, 0 }, { dlyOn, 0 }, { revOn, 0 }, { imgOn, 0 }, { limOn, 0 } } }
        };
        return defs;
    }
}

RackPresetManager::RackPresetManager (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    refresh();
}

juce::File RackPresetManager::userDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("CUE").getChildFile ("CUERACK").getChildFile ("Racks");
    dir.createDirectory();
    return dir;
}

juce::ValueTree RackPresetManager::makeDefaultState() const
{
    auto state = apvts.copyState();
    for (int i = 0; i < state.getNumChildren(); ++i)
    {
        auto child = state.getChild (i);
        const auto id = child.getProperty ("id").toString();
        if (auto* ranged = apvts.getParameter (id))
            child.setProperty ("value", ranged->convertFrom0to1 (ranged->getDefaultValue()), nullptr);
    }
    return state;
}

juce::ValueTree RackPresetManager::makeFactoryState (const FactoryDefinition& def) const
{
    auto state = makeDefaultState();
    for (const auto& setting : def.settings)
        if (auto child = state.getChildWithProperty ("id", setting.id); child.isValid())
            child.setProperty ("value", setting.value, nullptr);

    static const juce::StringArray allPanels { "EQ", "COMP", "LIM", "CUE", "DLY", "VERB", "CRUSH",
                                                "IMG", "MASTER", "CHORUS", "FLANGER", "FLANGUS", "HALF", "AMP", "MOD" };
    juce::StringArray hidden;
    for (const auto& id : allPanels)
        if (! def.order.contains (id))
            hidden.add (id);

    state.setProperty ("uiOrder", def.order.joinIntoString (","), nullptr);
    state.setProperty ("uiHidden", hidden.joinIntoString (","), nullptr);
    state.setProperty ("presetName", def.name, nullptr);
    state.setProperty ("presetCategory", def.category, nullptr);
    state.setProperty ("presetFactory", true, nullptr);
    state.setProperty ("presetVersion", 4, nullptr);
    return state;
}

void RackPresetManager::refresh()
{
    entries.clear();
    for (const auto& def : factoryDefinitions())
        entries.push_back ({ def.name, def.category, true, {}, makeFactoryState (def) });

    auto files = userDirectory().findChildFiles (juce::File::findFiles, false, "*.cuerack");
    files.sort();
    for (const auto& file : files)
        if (auto xml = juce::parseXML (file))
            if (xml->hasTagName (apvts.state.getType()))
            {
                auto state = juce::ValueTree::fromXml (*xml);
                auto name = state.getProperty ("presetName", file.getFileNameWithoutExtension()).toString();
                auto category = state.getProperty ("presetCategory", "USER").toString();
                entries.push_back ({ name, category, false, file, {} });
            }
}

bool RackPresetManager::load (int index)
{
    if (index < 0 || index >= (int) entries.size())
        return false;

    auto state = entries[(size_t) index].state.createCopy();
    if (! entries[(size_t) index].factory)
    {
        auto xml = juce::parseXML (entries[(size_t) index].file);
        if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
            return false;
        state = juce::ValueTree::fromXml (*xml);
    }

    if (! state.isValid())
        return false;
    migrateState (state);
    apvts.replaceState (state);
    return true;
}

juce::String RackPresetManager::safeFilename (juce::String name)
{
    name = name.trim().toUpperCase();
    const juce::String legal = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ";
    name = name.retainCharacters (legal).replaceCharacter (' ', '-');
    while (name.contains ("--"))
        name = name.replace ("--", "-");
    return name.substring (0, 48).trimCharactersAtEnd ("-");
}

juce::File RackPresetManager::saveUser (const juce::String& requestedName, const juce::String& requestedCategory)
{
    auto name = requestedName.trim();
    if (name.isEmpty())
        return {};

    auto category = requestedCategory.trim().toUpperCase();
    if (category.isEmpty())
        category = "USER";

    auto state = apvts.copyState();
    state.setProperty ("presetName", name, nullptr);
    state.setProperty ("presetCategory", category, nullptr);
    state.setProperty ("presetFactory", false, nullptr);
    state.setProperty ("presetVersion", 4, nullptr);

    auto stem = safeFilename (name);
    if (stem.isEmpty())
        stem = "CUE-RACK";
    auto file = userDirectory().getChildFile (stem + ".cuerack");
    int suffix = 2;
    while (file.existsAsFile())
        file = userDirectory().getChildFile (stem + "-" + juce::String (suffix++) + ".cuerack");

    if (auto xml = state.createXml(); xml != nullptr && xml->writeTo (file))
    {
        refresh();
        return file;
    }
    return {};
}

bool RackPresetManager::deleteUser (int index)
{
    if (index < 0 || index >= (int) entries.size() || entries[(size_t) index].factory)
        return false;
    const auto ok = entries[(size_t) index].file.deleteFile();
    refresh();
    return ok;
}

int RackPresetManager::findByName (const juce::String& name) const
{
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].name == name)
            return i;
    return -1;
}
}
