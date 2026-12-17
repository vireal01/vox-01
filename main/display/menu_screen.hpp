#pragma once

#include "controls/topic_menu.hpp"
#include "oled_text.hpp"

namespace oled {

Frame menu_frame(const menu::TopicMenu& state, std::size_t ready, bool playing, bool bank_ok);

}  // namespace oled
