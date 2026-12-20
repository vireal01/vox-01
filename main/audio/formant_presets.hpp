#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace voice {

struct FormantPreset {
    std::string_view name;
    float mouth_scale;
    float throat_scale;
    float spectral_tilt;
    float audition_voicing;
};

// Panel order, from the counterclockwise to the clockwise end.
inline constexpr std::array kFormantPresets{
    FormantPreset{"Sub",     0.62f, 0.68f, 0.97f, 1.00f},
    FormantPreset{"Velvet",  0.87f, 0.90f, 0.86f, 0.96f},
    FormantPreset{"Neutral", 1.00f, 1.00f, 0.80f, 1.00f},
    FormantPreset{"Forward", 1.08f, 1.12f, 0.71f, 1.00f},
    FormantPreset{"Bright",  1.20f, 1.24f, 0.60f, 1.00f},
    FormantPreset{"Glass",   1.43f, 1.53f, 0.34f, 1.00f},
    FormantPreset{"Thin",    1.28f, 1.39f, 0.47f, 0.91f},
};
inline constexpr std::size_t kDefaultFormantPreset = 2;

inline constexpr std::size_t kFormantFxPreset = kFormantPresets.size();
inline constexpr std::size_t kFormantPanelCount = kFormantFxPreset + 1;
inline constexpr std::string_view kPanelFxName = "FLG+CHORUS";

constexpr std::size_t panel_preset_zone(int percent, std::size_t count)
{
    const auto position = static_cast<std::size_t>(std::clamp(percent, 0, 100));
    return std::min(position * count / 100, count - 1);
}

constexpr std::size_t panel_preset_at(int percent, std::optional<std::size_t> current, std::size_t count)
{
    const auto candidate = panel_preset_zone(percent, count);
    if (!current || candidate == *current) return candidate;
    // One percentage point of hysteresis past the boundary in either direction.
    return candidate > *current ? std::max(*current, panel_preset_zone(percent - 1, count))
                                : std::min(*current, panel_preset_zone(percent + 1, count));
}

constexpr std::size_t formant_preset_zone(int percent)
{
    return panel_preset_zone(percent, kFormantPanelCount);
}

constexpr std::size_t formant_preset_at(int percent, std::optional<std::size_t> current)
{
    return panel_preset_at(percent, current, kFormantPanelCount);
}

constexpr float tools_pitch_hz(int percent) { return 80.0F + 1.4F * percent; }

}  // namespace voice
