#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/GraphicEQConstants.h"

#include <array>
#include <cmath>

// ============================================================================
// CUE RACK parameter definitions.
// Chain (for the later DSP phase): IN > EQ > COMP > CRUSH > DELAY > REVERB
//                                  > IMAGER > LIMITER > OUT
// The EQ is the four-band parametric the panel shows: frequency, gain and Q
// per band, with the outer two switchable to shelves. The ten graphic-EQ gain
// IDs from the interim graphic build remain registered (and inert) so that
// parameter indices, and the automation bound to them, stay put.
// ============================================================================

namespace cue::pid
{
    // Global rack performance controls
    inline constexpr auto rackOn         = "rack_on";
    inline constexpr auto rackMix        = "rack_mix";
    inline constexpr auto macroCharacter = "macro_character";
    inline constexpr auto macroMotion    = "macro_motion";
    inline constexpr auto macroSpace     = "macro_space";
    inline constexpr auto macroFinish    = "macro_finish";

    // Legacy parametric EQ IDs remain registered so old state chunks can be
    // translated without losing parameter data.
    inline constexpr auto eqOn        = "eq_on";
    inline constexpr auto eqB1Freq    = "eq_b1_freq";
    inline constexpr auto eqB1Gain    = "eq_b1_gain";
    inline constexpr auto eqB1Q       = "eq_b1_q";
    inline constexpr auto eqB2Freq    = "eq_b2_freq";
    inline constexpr auto eqB2Gain    = "eq_b2_gain";
    inline constexpr auto eqB2Q       = "eq_b2_q";
    inline constexpr auto eqB3Freq    = "eq_b3_freq";
    inline constexpr auto eqB3Gain    = "eq_b3_gain";
    inline constexpr auto eqB3Q       = "eq_b3_q";
    inline constexpr auto eqB4Freq    = "eq_b4_freq";
    inline constexpr auto eqB4Gain    = "eq_b4_gain";
    inline constexpr auto eqB4Q       = "eq_b4_q";
    inline constexpr auto eqLfShelf   = "eq_lf_shelf";
    inline constexpr auto eqHfShelf   = "eq_hf_shelf";

    // Compressor (CUE optical/tube model; legacy IDs retained for automation)
    inline constexpr auto compOn      = "comp_on";
    inline constexpr auto compThresh  = "comp_thresh";
    inline constexpr auto compRatio   = "comp_ratio";
    inline constexpr auto compAttack  = "comp_attack";
    inline constexpr auto compRelease = "comp_release";
    inline constexpr auto compKnee    = "comp_knee";
    inline constexpr auto compThrust  = "comp_thrust";
    inline constexpr auto compType    = "comp_type";
    inline constexpr auto compMakeup  = "comp_makeup";
    inline constexpr auto compMix     = "comp_mix";

    // Limiter (multiband, L3-style)
    inline constexpr auto limOn       = "lim_on";
    inline constexpr auto limGain     = "lim_gain";
    inline constexpr auto limCeiling  = "lim_ceiling";
    inline constexpr auto limRelease  = "lim_release";
    inline constexpr auto limAutoRel  = "lim_autorel";   // ARC auto-release
    inline constexpr auto limTruePeak = "lim_truepeak";  // inter-sample peak ceiling

    // Reverb
    inline constexpr auto revOn       = "rev_on";
    inline constexpr auto revSize     = "rev_size";
    inline constexpr auto revDecay    = "rev_decay";
    inline constexpr auto revDamp     = "rev_damp";
    inline constexpr auto revPredelay = "rev_predelay";
    inline constexpr auto revWidth    = "rev_width";
    inline constexpr auto revMix      = "rev_mix";
    inline constexpr auto revMode     = "rev_mode";

    // Delay
    inline constexpr auto dlyOn       = "dly_on";
    inline constexpr auto dlyTime     = "dly_time";
    inline constexpr auto dlySync     = "dly_sync";
    inline constexpr auto dlyDiv      = "dly_div";
    inline constexpr auto dlyFeedback = "dly_feedback";
    inline constexpr auto dlyTone     = "dly_tone";
    inline constexpr auto dlyPingPong = "dly_pingpong";
    inline constexpr auto dlyMix      = "dly_mix";

    // Bit crusher
    inline constexpr auto crushOn     = "crush_on";
    inline constexpr auto crushMode   = "crush_mode";
    inline constexpr auto crushBits   = "crush_bits";
    inline constexpr auto crushRate   = "crush_rate";
    inline constexpr auto crushDrive  = "crush_drive";
    inline constexpr auto crushMix    = "crush_mix";

    // Dedicated valve/iron saturation. Belonged to the retired web rack; no
    // native panel reaches it, and it is registered non-automatable so hosts do
    // not list it. Kept registered for index stability and for sessions saved
    // while the web rack was live. See createParameterLayout().
    inline constexpr auto satOn       = "sat_on";
    inline constexpr auto satMode     = "sat_mode";
    inline constexpr auto satDrive    = "sat_drive";
    inline constexpr auto satTone     = "sat_tone";
    inline constexpr auto satMix      = "sat_mix";

    // Chorus
    inline constexpr auto chOn        = "ch_on";
    inline constexpr auto chRate      = "ch_rate";
    inline constexpr auto chDepth     = "ch_depth";
    inline constexpr auto chDelay     = "ch_delay";
    inline constexpr auto chFeedback  = "ch_feedback";
    inline constexpr auto chMix       = "ch_mix";

    // Flanger
    inline constexpr auto flOn        = "fl_on";
    inline constexpr auto flRate      = "fl_rate";
    inline constexpr auto flDepth     = "fl_depth";
    inline constexpr auto flFeedback  = "fl_feedback";
    inline constexpr auto flMix       = "fl_mix";

    // Flangus (multi-voice ensemble flanger)
    inline constexpr auto fgOn        = "fg_on";
    inline constexpr auto fgRate      = "fg_rate";
    inline constexpr auto fgDepth     = "fg_depth";
    inline constexpr auto fgSpread    = "fg_spread";
    inline constexpr auto fgMix       = "fg_mix";

    // Halftime
    inline constexpr auto htOn        = "ht_on";
    inline constexpr auto htSpeed     = "ht_speed";
    inline constexpr auto htWindow    = "ht_window";
    inline constexpr auto htSmooth    = "ht_smooth";
    inline constexpr auto htMix       = "ht_mix";
    inline constexpr auto htSync      = "ht_sync";      // tempo-sync the grain window
    inline constexpr auto htBars      = "ht_bars";      // window length in bars when synced

    // Guitar amp
    inline constexpr auto ampOn       = "amp_on";
    inline constexpr auto ampPreset   = "amp_preset";
    inline constexpr auto ampDrive    = "amp_drive";
    inline constexpr auto ampBass     = "amp_bass";
    inline constexpr auto ampMid      = "amp_mid";
    inline constexpr auto ampTreble   = "amp_treble";
    inline constexpr auto ampLevel    = "amp_level";
    inline constexpr auto ampMix      = "amp_mix";

    // Stereo imager
    inline constexpr auto imgOn       = "img_on";
    inline constexpr auto imgWidth    = "img_width";
    inline constexpr auto imgBassMono = "img_bassmono";
    inline constexpr auto imgXover    = "img_xover";
    inline constexpr auto imgPan      = "img_pan";

    // Unified web modulation suite, retired with the web rack: the native rack
    // owns CHORUS, FLANGER and FLANGUS as separate panels instead. Registered
    // non-automatable for the same reasons as the saturation block above.
    inline constexpr auto modOn       = "mod_on";
    inline constexpr auto modMode     = "mod_mode";
    inline constexpr auto modRate     = "mod_rate";
    inline constexpr auto modDepth    = "mod_depth";
    inline constexpr auto modFeedback = "mod_feedback";
    inline constexpr auto modMix      = "mod_mix";
    inline constexpr auto modChorusOn = "mod_chorus_on";
    inline constexpr auto modFlangerOn = "mod_flanger_on";
    inline constexpr auto modFlangusOn = "mod_flangus_on";

    // Master
    inline constexpr auto masterIn    = "master_in";
    inline constexpr auto masterOut   = "master_out";
}

namespace cue
{
    // Legacy seven-position frequency tables. These are retained only to
    // migrate racks saved before the EQ gained continuous frequency sweeps.
    inline constexpr float legacyEqFrequencies[4][7]
    {
        { 30.0f, 40.0f, 50.0f, 100.0f, 200.0f, 300.0f, 400.0f },
        { 75.0f, 150.0f, 180.0f, 240.0f, 500.0f, 700.0f, 1000.0f },
        { 800.0f, 1500.0f, 2000.0f, 3000.0f, 4000.0f, 5000.0f, 6500.0f },
        { 2500.0f, 5000.0f, 7000.0f, 10000.0f, 12500.0f, 15000.0f, 20000.0f }
    };

    inline void migrateLegacyEqFrequencies (juce::ValueTree state)
    {
        const char* ids[] { pid::eqB1Freq, pid::eqB2Freq, pid::eqB3Freq, pid::eqB4Freq };
        for (int band = 0; band < 4; ++band)
            if (auto child = state.getChildWithProperty ("id", ids[band]); child.isValid())
            {
                const auto stored = (float) child.getProperty ("value", 0.0f);
                const auto legacyIndex = juce::roundToInt (stored);
                if (stored >= 0.0f && stored <= 6.0f
                    && juce::approximatelyEqual (stored, (float) legacyIndex))
                    child.setProperty ("value", legacyEqFrequencies[band][legacyIndex], nullptr);
            }
    }

    inline float stateParameterValue (const juce::ValueTree& state,
                                      const char* id, float fallback)
    {
        if (const auto child = state.getChildWithProperty ("id", id); child.isValid())
            return (float) child.getProperty ("value", fallback);
        return fallback;
    }

    inline void setStateParameterValue (juce::ValueTree state, const char* id, float value)
    {
        if (auto child = state.getChildWithProperty ("id", id); child.isValid())
        {
            child.setProperty ("value", value, nullptr);
            return;
        }

        const auto childType = state.getNumChildren() > 0
                                 ? state.getChild (0).getType()
                                 : juce::Identifier ("PARAM");
        juce::ValueTree child (childType);
        child.setProperty ("id", id, nullptr);
        child.setProperty ("value", value, nullptr);
        state.addChild (child, -1, nullptr);
    }

    // Old states do not contain the ten new parameters. Seed every missing
    // child explicitly: APVTS otherwise retains the value from the previously
    // loaded preset. Four legacy curves are approximated at the nearest octave
    // fader so the migrated sound is visible and editable.
    inline void migrateState (juce::ValueTree state)
    {
        migrateLegacyEqFrequencies (state);

        bool hasCompleteGraphicEq = true;
        for (const auto* id : graphic_eq::gainParameterIds)
            hasCompleteGraphicEq = hasCompleteGraphicEq
                                   && state.getChildWithProperty ("id", id).isValid();

        std::array<float, graphic_eq::bandCount> migratedGains {};
        if (! hasCompleteGraphicEq)
        {
            constexpr const char* legacyFrequencyIds[]
            {
                pid::eqB1Freq, pid::eqB2Freq, pid::eqB3Freq, pid::eqB4Freq
            };
            constexpr const char* legacyGainIds[]
            {
                pid::eqB1Gain, pid::eqB2Gain, pid::eqB3Gain, pid::eqB4Gain
            };
            constexpr float legacyDefaultFrequencies[] { 100.0f, 500.0f, 3000.0f, 12500.0f };

            for (int legacyBand = 0; legacyBand < 4; ++legacyBand)
            {
                const auto frequency = juce::jmax (
                    20.0f, stateParameterValue (state, legacyFrequencyIds[legacyBand],
                                                legacyDefaultFrequencies[legacyBand]));
                const auto gain = stateParameterValue (state, legacyGainIds[legacyBand], 0.0f);

                int nearestBand = 0;
                auto nearestDistance = std::abs (std::log (
                    frequency / graphic_eq::frequenciesHz[0]));
                for (int band = 1; band < graphic_eq::bandCount; ++band)
                {
                    const auto distance = std::abs (std::log (
                        frequency / graphic_eq::frequenciesHz[(size_t) band]));
                    if (distance < nearestDistance)
                    {
                        nearestDistance = distance;
                        nearestBand = band;
                    }
                }
                migratedGains[(size_t) nearestBand] += gain;
            }
        }

        for (int band = 0; band < graphic_eq::bandCount; ++band)
        {
            const auto* id = graphic_eq::gainParameterIds[(size_t) band];
            if (! state.getChildWithProperty ("id", id).isValid())
                setStateParameterValue (state, id,
                                        juce::jlimit (-12.0f, 12.0f,
                                                      migratedGains[(size_t) band]));
        }

        struct AddedParameterDefault
        {
            const char* id;
            float value;
        };

        constexpr AddedParameterDefault addedParameterDefaults[]
        {
            { pid::satOn, 0.0f },       { pid::satMode, 0.0f },
            { pid::satDrive, 12.0f },   { pid::satTone, 1.0f },
            { pid::satMix, 100.0f },    { pid::imgPan, 0.0f },
            { pid::modOn, 0.0f },       { pid::modMode, 0.0f },
            { pid::modRate, 1.5f },     { pid::modDepth, 65.0f },
            { pid::modFeedback, 40.0f }, { pid::modMix, 50.0f },
            { pid::revMode, 0.0f },      { pid::crushMode, 0.0f }
        };

        for (const auto& parameter : addedParameterDefaults)
            if (! state.getChildWithProperty ("id", parameter.id).isValid())
                setStateParameterValue (state, parameter.id, parameter.value);

        // Migrate the former single-choice modulation mode to the equivalent
        // independent enable switch. New controls are tail-appended below so
        // existing host automation indices remain stable.
        const auto legacyModMode = juce::jlimit (
            0, 2, juce::roundToInt (stateParameterValue (state, pid::modMode, 0.0f)));
        constexpr const char* modulationEnableIds[]
        {
            pid::modChorusOn, pid::modFlangerOn, pid::modFlangusOn
        };
        for (int mode = 0; mode < 3; ++mode)
            if (! state.getChildWithProperty ("id", modulationEnableIds[mode]).isValid())
                setStateParameterValue (state, modulationEnableIds[mode],
                                        mode == legacyModMode ? 1.0f : 0.0f);

        state.setProperty ("eqModel", 2, nullptr);
        state.setProperty ("webControlModel", 2, nullptr);
    }

    inline const juce::StringArray compRatios   { "1.5:1", "2:1", "3:1", "4:1", "6:1", "10:1", "LIM" };   // LIM = inf:1, like the hardware
    inline const juce::StringArray compAttacks  { ".03", ".1", ".3", "1", "3", "10", "30" };            // ms
    inline const juce::StringArray compKnees    { "HARD", "MED", "SOFT" };
    inline const juce::StringArray compThrusts  { "NORM", "MED", "LOUD" };
    inline const juce::StringArray compTypes    { "API VCA", "OPTO T4" };                               // indices retained for session compatibility
    inline const juce::StringArray delayDivs    { "1/1", "1/2", "1/4", "1/4.", "1/4T", "1/8", "1/8.", "1/8T", "1/16" };
    inline const juce::StringArray halftimeSpeeds { "1/2X", "1/4X" };
    inline const juce::StringArray halftimeBars  { "1/2", "1", "2", "4", "8" };   // bars, when synced
    inline const juce::StringArray saturationModes { "TRIODE 2ND", "PENTODE 3RD", "IRON CORE" };
    inline const juce::StringArray modulationModes { "BOSS CE-1", "FLANGER", "FLANGUS 3-TAP" };
    inline const juce::StringArray reverbModes { "EMT 140 BRIGHT", "EMT 140 WARM", "DATTORRO 3D" };
    inline const juce::StringArray crusherModes { "SP-1200", "AKAI S900", "CHIPTUNE" };

    // Voicings after famous amplifiers (evocative, not trademarked)
    inline const juce::StringArray ampPresets { "JZ CLEAN", "TWEED 57", "BASS 59",
                                                "BRIT PLEXI", "BRIT AC", "RECTO" };

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        using namespace juce;
        using P     = AudioParameterFloat;
        using Pb    = AudioParameterBool;
        using Pc    = AudioParameterChoice;
        using Range = NormalisableRange<float>;

        auto dB   = AudioParameterFloatAttributes().withLabel ("dB");
        auto ms   = AudioParameterFloatAttributes().withLabel ("ms");
        auto sec  = AudioParameterFloatAttributes().withLabel ("s");
        auto hz   = AudioParameterFloatAttributes().withLabel ("Hz");
        auto pct  = AudioParameterFloatAttributes().withLabel ("%");

        AudioProcessorValueTreeState::ParameterLayout layout;

        // -------------------------------------------------- Global rack
        layout.add (std::make_unique<Pb> (ParameterID { pid::rackOn, 1 },         "Rack On", true),
                    std::make_unique<P>  (ParameterID { pid::rackMix, 1 },        "Rack Mix", Range (0.0f, 100.0f, 1.0f), 100.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::macroCharacter, 1 }, "Macro Character", Range (0.0f, 100.0f, 1.0f), 0.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::macroMotion, 1 },    "Macro Motion",    Range (0.0f, 100.0f, 1.0f), 0.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::macroSpace, 1 },     "Macro Space",     Range (0.0f, 100.0f, 1.0f), 0.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::macroFinish, 1 },    "Macro Finish",    Range (0.0f, 100.0f, 1.0f), 0.0f, pct));

        // -------------------------------------------------- EQ
        layout.add (std::make_unique<Pb> (ParameterID { pid::eqOn, 1 },      "EQ On", true),
                    std::make_unique<P>  (ParameterID { pid::eqB1Freq, 1 },  "EQ Swell Frequency",   Range (20.0f, 20000.0f, 1.0f, 0.25f), 100.0f, hz),
                    std::make_unique<P>  (ParameterID { pid::eqB1Gain, 1 },  "EQ LF Gain",  Range (-12.0f, 12.0f, 0.5f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::eqB1Q, 1 },     "EQ LF Q",     Range (0.30f, 8.0f, 0.01f, 0.38f), 0.70f),
                    std::make_unique<P>  (ParameterID { pid::eqB2Freq, 1 },  "EQ Body Frequency",    Range (20.0f, 20000.0f, 1.0f, 0.25f), 500.0f, hz),
                    std::make_unique<P>  (ParameterID { pid::eqB2Gain, 1 },  "EQ LMF Gain", Range (-12.0f, 12.0f, 0.5f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::eqB2Q, 1 },     "EQ LMF Q",    Range (0.30f, 8.0f, 0.01f, 0.38f), 0.70f),
                    std::make_unique<P>  (ParameterID { pid::eqB3Freq, 1 },  "EQ Edge Frequency",    Range (20.0f, 20000.0f, 1.0f, 0.25f), 3000.0f, hz),
                    std::make_unique<P>  (ParameterID { pid::eqB3Gain, 1 },  "EQ HMF Gain", Range (-12.0f, 12.0f, 0.5f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::eqB3Q, 1 },     "EQ HMF Q",    Range (0.30f, 8.0f, 0.01f, 0.38f), 0.70f),
                    std::make_unique<P>  (ParameterID { pid::eqB4Freq, 1 },  "EQ Shimmer Frequency", Range (20.0f, 20000.0f, 1.0f, 0.25f), 12500.0f, hz),
                    std::make_unique<P>  (ParameterID { pid::eqB4Gain, 1 },  "EQ HF Gain",  Range (-12.0f, 12.0f, 0.5f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::eqB4Q, 1 },     "EQ HF Q",     Range (0.30f, 8.0f, 0.01f, 0.38f), 0.70f),
                    std::make_unique<Pb> (ParameterID { pid::eqLfShelf, 1 }, "EQ LF Shelf", false),
                    std::make_unique<Pb> (ParameterID { pid::eqHfShelf, 1 }, "EQ HF Shelf", false));

        // -------------------------------------------------- Compressor (in the default
        //                                                    rack, but off by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::compOn, 1 },      "Comp On", false),
                    std::make_unique<P>  (ParameterID { pid::compThresh, 1 },  "Comp Threshold", Range (-40.0f, 10.0f, 0.1f), 0.0f, dB),
                    std::make_unique<Pc> (ParameterID { pid::compRatio, 1 },   "Comp Ratio",   compRatios, 2),
                    std::make_unique<Pc> (ParameterID { pid::compAttack, 1 },  "Comp Attack",  compAttacks, 3),
                    std::make_unique<P>  (ParameterID { pid::compRelease, 1 }, "Comp Release", Range (0.05f, 2.0f, 0.01f, 0.5f), 0.3f, sec),
                    std::make_unique<Pc> (ParameterID { pid::compKnee, 1 },    "Comp Knee",    compKnees, 1),
                    std::make_unique<Pc> (ParameterID { pid::compThrust, 1 },  "Comp Thrust",  compThrusts, 0),
                    std::make_unique<Pc> (ParameterID { pid::compType, 1 },    "Comp Type",    compTypes, 0),
                    std::make_unique<P>  (ParameterID { pid::compMakeup, 1 },  "Comp Makeup",  Range (-6.0f, 24.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::compMix, 1 },     "Comp Mix",     Range (0.0f, 100.0f, 1.0f), 100.0f, pct));

        // -------------------------------------------------- Limiter (multiband, L3-style;
        //                                                    off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::limOn, 1 },       "Limiter On", false),
                    std::make_unique<P>  (ParameterID { pid::limGain, 1 },     "Limiter Gain",    Range (0.0f, 24.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::limCeiling, 1 },  "Limiter Ceiling", Range (-20.0f, 0.0f, 0.1f), -0.3f, dB),
                    std::make_unique<P>  (ParameterID { pid::limRelease, 1 },  "Limiter Release", Range (1.0f, 1000.0f, 1.0f, 0.4f), 100.0f, ms),
                    std::make_unique<Pb> (ParameterID { pid::limAutoRel, 1 },  "Limiter Auto Release", true),
                    std::make_unique<Pb> (ParameterID { pid::limTruePeak, 1 }, "Limiter True Peak",    true));

        // -------------------------------------------------- Reverb (in the default rack,
        //                                                    but off by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::revOn, 1 },       "Reverb On", false),
                    std::make_unique<P>  (ParameterID { pid::revSize, 1 },     "Reverb Size",      Range (0.0f, 100.0f, 1.0f), 50.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::revDecay, 1 },    "Reverb Decay",     Range (0.1f, 15.0f, 0.1f, 0.4f), 2.0f, sec),
                    std::make_unique<P>  (ParameterID { pid::revDamp, 1 },     "Reverb Damp",      Range (0.0f, 100.0f, 1.0f), 50.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::revPredelay, 1 }, "Reverb Pre-Delay", Range (0.0f, 200.0f, 1.0f), 20.0f, ms),
                    std::make_unique<P>  (ParameterID { pid::revWidth, 1 },    "Reverb Width",     Range (0.0f, 100.0f, 1.0f), 100.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::revMix, 1 },      "Reverb Mix",       Range (0.0f, 100.0f, 1.0f), 25.0f, pct));

        // -------------------------------------------------- Delay (in the default rack,
        //                                                    but off by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::dlyOn, 1 },       "Delay On", false),
                    std::make_unique<P>  (ParameterID { pid::dlyTime, 1 },     "Delay Time",     Range (1.0f, 2000.0f, 1.0f, 0.35f), 350.0f, ms),
                    std::make_unique<Pb> (ParameterID { pid::dlySync, 1 },     "Delay Sync", false),
                    std::make_unique<Pc> (ParameterID { pid::dlyDiv, 1 },      "Delay Division", delayDivs, 2),
                    std::make_unique<P>  (ParameterID { pid::dlyFeedback, 1 }, "Delay Feedback", Range (0.0f, 95.0f, 1.0f), 35.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::dlyTone, 1 },     "Delay Tone",     Range (200.0f, 12000.0f, 1.0f, 0.3f), 6000.0f, hz),
                    std::make_unique<Pb> (ParameterID { pid::dlyPingPong, 1 }, "Delay Ping-Pong", false),
                    std::make_unique<P>  (ParameterID { pid::dlyMix, 1 },      "Delay Mix",      Range (0.0f, 100.0f, 1.0f), 25.0f, pct));

        // -------------------------------------------------- Bit crusher (off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::crushOn, 1 },    "Crusher On", false),
                    std::make_unique<P>  (ParameterID { pid::crushBits, 1 },  "Crusher Bits",  Range (1.0f, 16.0f, 0.5f), 16.0f),
                    std::make_unique<P>  (ParameterID { pid::crushRate, 1 },  "Crusher Rate",  Range (1.0f, 50.0f, 1.0f), 1.0f, AudioParameterFloatAttributes().withLabel ("x")),
                    std::make_unique<P>  (ParameterID { pid::crushDrive, 1 }, "Crusher Drive", Range (0.0f, 24.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::crushMix, 1 },   "Crusher Mix",   Range (0.0f, 100.0f, 1.0f), 100.0f, pct));

        // -------------------------------------------------- Chorus (off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::chOn, 1 },       "Chorus On", false),
                    std::make_unique<P>  (ParameterID { pid::chRate, 1 },     "Chorus Rate",     Range (0.05f, 5.0f, 0.01f, 0.5f), 0.8f, hz),
                    std::make_unique<P>  (ParameterID { pid::chDepth, 1 },    "Chorus Depth",    Range (0.0f, 100.0f, 1.0f), 35.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::chDelay, 1 },    "Chorus Delay",    Range (5.0f, 30.0f, 0.1f), 18.0f, ms),
                    std::make_unique<P>  (ParameterID { pid::chFeedback, 1 }, "Chorus Feedback", Range (-95.0f, 95.0f, 1.0f), 0.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::chMix, 1 },      "Chorus Mix",      Range (0.0f, 100.0f, 1.0f), 50.0f, pct));

        // -------------------------------------------------- Flanger (off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::flOn, 1 },       "Flanger On", false),
                    std::make_unique<P>  (ParameterID { pid::flRate, 1 },     "Flanger Rate",     Range (0.05f, 5.0f, 0.01f, 0.5f), 0.3f, hz),
                    std::make_unique<P>  (ParameterID { pid::flDepth, 1 },    "Flanger Depth",    Range (0.0f, 100.0f, 1.0f), 60.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::flFeedback, 1 }, "Flanger Feedback", Range (-95.0f, 95.0f, 1.0f), 40.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::flMix, 1 },      "Flanger Mix",      Range (0.0f, 100.0f, 1.0f), 50.0f, pct));

        // -------------------------------------------------- Flangus (off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::fgOn, 1 },     "Flangus On", false),
                    std::make_unique<P>  (ParameterID { pid::fgRate, 1 },   "Flangus Rate",   Range (0.05f, 3.0f, 0.01f, 0.5f), 0.4f, hz),
                    std::make_unique<P>  (ParameterID { pid::fgDepth, 1 },  "Flangus Depth",  Range (0.0f, 100.0f, 1.0f), 50.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::fgSpread, 1 }, "Flangus Spread", Range (0.0f, 100.0f, 1.0f), 70.0f, pct),
                    std::make_unique<P>  (ParameterID { pid::fgMix, 1 },    "Flangus Mix",    Range (0.0f, 100.0f, 1.0f), 50.0f, pct));

        // -------------------------------------------------- Halftime (off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::htOn, 1 },     "Halftime On", false),
                    std::make_unique<Pc> (ParameterID { pid::htSpeed, 1 },  "Halftime Speed", halftimeSpeeds, 0),
                    std::make_unique<P>  (ParameterID { pid::htWindow, 1 }, "Halftime Window", Range (80.0f, 1000.0f, 1.0f, 0.5f), 350.0f, ms),
                    std::make_unique<P>  (ParameterID { pid::htSmooth, 1 }, "Halftime Smooth", Range (2.0f, 80.0f, 0.5f), 20.0f, ms),
                    std::make_unique<P>  (ParameterID { pid::htMix, 1 },    "Halftime Mix",    Range (0.0f, 100.0f, 1.0f), 100.0f, pct),
                    std::make_unique<Pb> (ParameterID { pid::htSync, 1 },   "Halftime Sync", false),
                    std::make_unique<Pc> (ParameterID { pid::htBars, 1 },   "Halftime Bars", halftimeBars, 1));

        // -------------------------------------------------- Guitar amp (off + toolbar by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::ampOn, 1 },     "Amp On", false),
                    std::make_unique<Pc> (ParameterID { pid::ampPreset, 1 }, "Amp Preset", ampPresets, 1),
                    std::make_unique<P>  (ParameterID { pid::ampDrive, 1 },  "Amp Drive",  Range (0.0f, 36.0f, 0.1f), 12.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::ampBass, 1 },   "Amp Bass",   Range (-12.0f, 12.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::ampMid, 1 },    "Amp Mid",    Range (-12.0f, 12.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::ampTreble, 1 }, "Amp Treble", Range (-12.0f, 12.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::ampLevel, 1 },  "Amp Level",  Range (-24.0f, 12.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P>  (ParameterID { pid::ampMix, 1 },    "Amp Mix",    Range (0.0f, 100.0f, 1.0f), 100.0f, pct));

        // -------------------------------------------------- Stereo imager (in the default
        //                                                    rack, but off by default)
        layout.add (std::make_unique<Pb> (ParameterID { pid::imgOn, 1 },       "Imager On", false),
                    std::make_unique<P>  (ParameterID { pid::imgWidth, 1 },    "Imager Width",     Range (0.0f, 200.0f, 1.0f), 100.0f, pct),
                    std::make_unique<Pb> (ParameterID { pid::imgBassMono, 1 }, "Imager Bass Mono", false),
                    std::make_unique<P>  (ParameterID { pid::imgXover, 1 },    "Imager Crossover", Range (60.0f, 500.0f, 1.0f, 0.5f), 120.0f, hz));

        // -------------------------------------------------- Master
        layout.add (std::make_unique<P> (ParameterID { pid::masterIn, 1 },  "Input Trim",  Range (-24.0f, 24.0f, 0.1f), 0.0f, dB),
                    std::make_unique<P> (ParameterID { pid::masterOut, 1 }, "Output Trim", Range (-24.0f, 24.0f, 0.1f), 0.0f, dB));

        // The ten graphic-EQ gains from the interim graphic-EQ build. The audio
        // path is the four-band parametric above again, so these no longer
        // shape anything: they stay registered because removing them would
        // shift the index of every parameter appended after them and break
        // automation in sessions already saved, and they are marked
        // non-automatable so hosts stop offering ten lanes that do nothing.
        for (int band = 0; band < graphic_eq::bandCount; ++band)
            layout.add (std::make_unique<P> (
                ParameterID { graphic_eq::gainParameterIds[(size_t) band], 1 },
                String ("Graphic EQ ") + String (graphic_eq::frequencyLabels[(size_t) band]) + " Gain",
                Range (-12.0f, 12.0f, 0.5f), 0.0f, dB.withAutomatable (false)));

        // Web-rack parameters are appended so every pre-existing host-visible
        // parameter keeps its original index and automation identity.
        //
        // SAT and MOD belonged to the retired web rack and have no panel in the
        // native one, so nothing in the UI can reach them - but they are real
        // processors sitting at the tail of the chain, after LIM and after
        // everything the user can rearrange. Automating "Saturation On" from
        // the host therefore inserted saturation downstream of the brickwall
        // limiter, with no way to move it. They are marked non-automatable so
        // hosts stop listing them, the same treatment the dead graphic-EQ gains
        // above get, and for the same reason they stay registered: removing
        // them outright would shift the index of every parameter appended after
        // them and break automation in sessions already saved.
        const auto retiredBool   = AudioParameterBoolAttributes().withAutomatable (false);
        const auto retiredChoice = AudioParameterChoiceAttributes().withAutomatable (false);
        const auto retiredDb     = dB.withAutomatable (false);
        const auto retiredPct    = pct.withAutomatable (false);
        const auto retiredHz     = hz.withAutomatable (false);

        layout.add (std::make_unique<Pb> (ParameterID { pid::satOn, 1 },     "Saturation On", false, retiredBool),
                    std::make_unique<Pc> (ParameterID { pid::satMode, 1 },   "Saturation Mode", saturationModes, 0, retiredChoice),
                    std::make_unique<P>  (ParameterID { pid::satDrive, 1 },  "Saturation Drive", Range (0.0f, 24.0f, 0.1f), 12.0f, retiredDb),
                    std::make_unique<P>  (ParameterID { pid::satTone, 1 },   "Saturation Tone", Range (-6.0f, 6.0f, 0.1f), 1.0f, retiredDb),
                    std::make_unique<P>  (ParameterID { pid::satMix, 1 },    "Saturation Mix", Range (0.0f, 100.0f, 1.0f), 100.0f, retiredPct),
                    std::make_unique<P>  (ParameterID { pid::imgPan, 1 },    "Imager Pan", Range (-100.0f, 100.0f, 1.0f), 0.0f, pct),
                    std::make_unique<Pb> (ParameterID { pid::modOn, 1 },     "Modulation On", false, retiredBool),
                    std::make_unique<Pc> (ParameterID { pid::modMode, 1 },   "Modulation Mode", modulationModes, 0, retiredChoice),
                    std::make_unique<P>  (ParameterID { pid::modRate, 1 },   "Modulation Rate", Range (0.05f, 5.0f, 0.01f, 0.5f), 1.5f, retiredHz),
                    std::make_unique<P>  (ParameterID { pid::modDepth, 1 },  "Modulation Depth", Range (0.0f, 100.0f, 1.0f), 65.0f, retiredPct),
                    std::make_unique<P>  (ParameterID { pid::modFeedback, 1 }, "Modulation Feedback", Range (-95.0f, 95.0f, 1.0f), 40.0f, retiredPct),
                    std::make_unique<P>  (ParameterID { pid::modMix, 1 },    "Modulation Mix", Range (0.0f, 100.0f, 1.0f), 50.0f, retiredPct));

        // Append each newly shipped control after every existing parameter.
        // Inserting revMode into the earlier Reverb group would change host
        // automation indices for all parameters that follow that group.
        layout.add (std::make_unique<Pc> (ParameterID { pid::revMode, 1 },
                                          "Reverb Mode", reverbModes, 0));

        // Kept at the tail to preserve every previously shipped automation index.
        layout.add (std::make_unique<Pc> (ParameterID { pid::crushMode, 1 },
                                          "Crusher Model", crusherModes, 0));

        // Independent suite enables are appended to preserve every previously
        // shipped parameter index and automation identity. Retired with the
        // rest of the MOD suite above: they only gate processors that MOD's own
        // enable already gates.
        layout.add (std::make_unique<Pb> (ParameterID { pid::modChorusOn, 1 },
                                          "Modulation Chorus On", true, retiredBool),
                    std::make_unique<Pb> (ParameterID { pid::modFlangerOn, 1 },
                                          "Modulation Flanger On", false, retiredBool),
                    std::make_unique<Pb> (ParameterID { pid::modFlangusOn, 1 },
                                          "Modulation Flangus On", false, retiredBool));

        return layout;
    }
}
