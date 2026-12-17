#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace oled {

inline constexpr std::size_t kWidth = 128;
inline constexpr std::size_t kPages = 8;  // Each page is eight vertical pixels.
using Frame = std::array<std::array<std::uint8_t, kWidth>, kPages>;

constexpr std::size_t text_width(std::string_view text) { return text.size() * 6; }
void draw_text(Frame& frame, std::size_t x, std::size_t y, std::string_view text, std::size_t scale = 1);
void invert_rect(Frame& frame, std::size_t x, std::size_t y, std::size_t width, std::size_t height);

// Starts at the left edge of first_page and clips at the bottom of the frame.
void draw_wrapped(Frame& frame, std::size_t first_page, std::string_view text);

}  // namespace oled
