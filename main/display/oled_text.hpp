#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace oled {

inline constexpr std::size_t kWidth = 128;
inline constexpr std::size_t kPages = 8;  // Each page is eight vertical pixels.
using Frame = std::array<std::array<std::uint8_t, kWidth>, kPages>;

// Starts at the left edge of first_page and clips at the bottom of the frame.
void draw_wrapped(Frame& frame, std::size_t first_page, std::string_view text);

}  // namespace oled
