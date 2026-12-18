#pragma once

#include <array>
#include <string_view>

#include "controls/menu.hpp"
#include "audio/voice_presets.hpp"
#include "oled_text.hpp"
#include "audio/viseme.hpp"

namespace oled {

Frame pots_frame(const std::array<std::string_view, 3>& labels,
                 const std::array<std::string_view, 3>& values);

Frame menu_frame(const menu::Menu& state, std::size_t ready, bool playing, bool bank_ok, unsigned beat = 0, bool pending = false);
Frame character_frame(voice::Engine engine, voice::ToolsPreset tools_preset, bool speaking);
void apply_character_viseme(Frame& frame, voice::Engine engine, voice::ToolsPreset tools_preset,
                            voice_experiment::Viseme mouth);
std::array<std::size_t, 4> mouth_rect(voice::Engine engine, voice::ToolsPreset tools_preset);

}  // namespace oled
