#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "synthesis_config.hpp"

namespace voice {

enum class Engine { pico, cmu };
constexpr std::string_view engine_name(Engine e) { return e == Engine::cmu ? "CMU SLT" : "PICO"; }

struct Model {
    unsigned id;
    std::string_view name;
};

inline constexpr Model kPicoModel{1, "PICO"};

enum class PresetId { normal, deep, slow, giant, nervous, tiny, sharp, alien };

struct Preset {
    std::string_view name;
    speech::SynthesisConfig synthesis;
};

inline constexpr std::array<Preset, 8> kPresets{{
    {"NORMAL", {100, 100, 100}},
    {"DEEP", {60, 80, 100}},
    {"SLOW", {90, 55, 100}},
    {"GIANT", {50, 65, 100}},
    {"NERVOUS", {130, 150, 100}},
    {"TINY", {170, 120, 100}},
    {"SHARP", {150, 100, 100}},
    {"ALIEN", {190, 75, 100}},
}};
inline constexpr auto kDefaultPreset = PresetId::normal;

constexpr std::size_t index(PresetId id)
{
    return static_cast<std::size_t>(id);
}

constexpr const Preset& preset(PresetId id)
{
    return kPresets[index(id)];
}

static_assert([] {
    for (const auto& entry : kPresets) {
        if (!entry.synthesis.valid()) {
            return false;
        }
    }
    return true;
}());

}  // namespace voice
