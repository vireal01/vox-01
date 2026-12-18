#pragma once

#include <array>
#include <string_view>

#include "controls/menu.hpp"
#include "oled_text.hpp"

namespace oled {

Frame pots_frame(const std::array<std::string_view, 3>& labels,
                 const std::array<std::string_view, 3>& values);

Frame menu_frame(const menu::Menu& state, std::size_t ready, bool playing, bool bank_ok, unsigned beat = 0, bool pending = false);

}  // namespace oled
