#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "synthesis_config.hpp"

namespace voice {

enum class Engine { pico, cmu, tinyttstools };
constexpr std::string_view engine_name(Engine e) {
    switch (e) {
    case Engine::pico: return "PICO";
    case Engine::cmu: return "CMU SLT";
    case Engine::tinyttstools: return "TinyTTSTools";
    }
    return "?";
}

enum class ToolsPreset { psola, formant, diphone };
#ifdef VOX_DIPHONE
inline constexpr std::array kToolsPresets{ToolsPreset::psola, ToolsPreset::formant, ToolsPreset::diphone};
inline constexpr std::array<std::string_view, 3> kToolsPresetNames{"PSOLA", "FORMANT", "DIPHONE"};
#else
inline constexpr std::array kToolsPresets{ToolsPreset::psola, ToolsPreset::formant};
inline constexpr std::array<std::string_view, 2> kToolsPresetNames{"PSOLA", "FORMANT"};
#endif
constexpr std::size_t tools_index(ToolsPreset id) { return static_cast<std::size_t>(id); }
constexpr std::string_view tools_preset_name(ToolsPreset id) { return kToolsPresetNames[tools_index(id)]; }
constexpr std::string_view selected_name(Engine engine, ToolsPreset tools_preset)
{
    if (engine == Engine::pico) return "PICO";
    if (engine == Engine::tinyttstools) return tools_preset_name(tools_preset);
    return engine_name(engine);
}

constexpr std::size_t engine_count() {
    return 1
#ifdef VOX_CMU
        + 1
#endif
#ifdef VOX_TTS_TOOLS
        + 1
#endif
        ;
}

constexpr Engine engine_at(std::size_t index) {
    if (index == 0) return Engine::pico;
#ifdef VOX_CMU
    if (index == 1) return Engine::cmu;
    index--;
#endif
#ifdef VOX_TTS_TOOLS
    if (index == 1) return Engine::tinyttstools;
#endif
    return Engine::pico;
}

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
