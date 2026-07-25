#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace cue
{
    class RackPresetManager
    {
    public:
        struct Entry
        {
            juce::String name, category;
            bool factory = false;
            juce::File file;
            juce::ValueTree state;
        };

        explicit RackPresetManager (juce::AudioProcessorValueTreeState&);

        void refresh();
        const std::vector<Entry>& getEntries() const noexcept { return entries; }
        bool load (int index);
        juce::File saveUser (const juce::String& name, const juce::String& category);
        bool deleteUser (int index);
        int findByName (const juce::String& name) const;

        static juce::File userDirectory();

        struct Setting { const char* id; float value; };
        struct FactoryDefinition
        {
            const char* name;
            const char* category;
            juce::StringArray order;
            std::vector<Setting> settings;
        };

    private:

        juce::ValueTree makeFactoryState (const FactoryDefinition&) const;
        juce::ValueTree makeDefaultState() const;
        static juce::String safeFilename (juce::String);

        juce::AudioProcessorValueTreeState& apvts;
        std::vector<Entry> entries;
    };
}
