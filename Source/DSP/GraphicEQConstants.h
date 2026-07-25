#pragma once

#include <array>

namespace cue::graphic_eq
{
    inline constexpr int bandCount = 10;

    inline constexpr auto gain31Id  = "eq_g31_gain";
    inline constexpr auto gain63Id  = "eq_g63_gain";
    inline constexpr auto gain125Id = "eq_g125_gain";
    inline constexpr auto gain250Id = "eq_g250_gain";
    inline constexpr auto gain500Id = "eq_g500_gain";
    inline constexpr auto gain1kId  = "eq_g1k_gain";
    inline constexpr auto gain2kId  = "eq_g2k_gain";
    inline constexpr auto gain4kId  = "eq_g4k_gain";
    inline constexpr auto gain8kId  = "eq_g8k_gain";
    inline constexpr auto gain16kId = "eq_g16k_gain";

    inline constexpr std::array<const char*, bandCount> gainParameterIds
    {
        gain31Id, gain63Id, gain125Id, gain250Id, gain500Id,
        gain1kId, gain2kId, gain4kId, gain8kId, gain16kId
    };

    inline constexpr std::array<float, bandCount> frequenciesHz
    {
        31.5f, 63.0f, 125.0f, 250.0f, 500.0f,
        1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f
    };

    inline constexpr std::array<const char*, bandCount> frequencyLabels
    {
        "31", "63", "125", "250", "500", "1K", "2K", "4K", "8K", "16K"
    };
}
