#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"

namespace cue
{
    // Limiter with a live gain-reduction LED ladder (lights top-down).
    class LimiterPanel final : public ModulePanel,
                               private juce::Timer
    {
    public:
        explicit LimiterPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "LIMITER", pid::limOn, colours::cueEmber) {}

        void setGRSource (std::function<float()> sourceDb)   // negative dB from processor
        {
            grSource = std::move (sourceDb);
            startTimerHz (30);
        }

    private:
        juce::Slider& gain    { addKnob (pid::limGain,    "GAIN", " DB") };
        juce::Slider& ceiling { addKnob (pid::limCeiling, "CEILING", " DB") };
        juce::Slider& release { addKnob (pid::limRelease, "RELEASE", " MS", 0) };

        juce::Rectangle<int> ledsRect;
        std::function<float()> grSource;
        float dispGr = 0.0f;

        static constexpr int numLeds = 12;

        void timerCallback() override
        {
            const auto target = grSource != nullptr ? juce::jmax (0.0f, -grSource()) : 0.0f;
            const auto next   = juce::jmax (target, dispGr - 0.9f);
            if (! juce::approximatelyEqual (next, dispGr))
            {
                dispGr = next;
                repaint (ledsRect);
            }
        }

        void layoutContent (juce::Rectangle<int> area) override
        {
            ledsRect = area.removeFromRight (30);
            const int cellH = area.getHeight() / 3;
            placeKnob (gain,    area.removeFromTop (cellH), 56);
            placeKnob (ceiling, area.removeFromTop (cellH), 56);
            placeKnob (release, area, 56);
        }

        void paintContent (juce::Graphics& g, juce::Rectangle<int>) override
        {
            if (ledsRect.getWidth() < 16 || ledsRect.getHeight() < 40)
                return;

            // Gain-reduction ladder: 1 dB per LED, lights from the top down
            auto r = ledsRect.toFloat().reduced (6.0f, 14.0f);
            for (int i = 0; i < numLeds; ++i)
            {
                const auto cy  = r.getY() + ((float) i + 0.5f) / (float) numLeds * r.getHeight();
                const auto cx  = r.getCentreX();
                const auto lit = dispGr >= (float) (i + 1) - 0.5f;

                g.setColour (colours::slot);
                g.fillEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
                if (lit)
                {
                    g.setColour (getAccent());
                    g.fillEllipse (cx - 2.6f, cy - 2.6f, 5.2f, 5.2f);
                }
                g.setColour (lit ? getAccent() : colours::creamDim.withAlpha (0.5f));
                g.drawEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f, 1.0f);
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LimiterPanel)
    };
}
