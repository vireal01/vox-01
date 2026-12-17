#include "oled_text.hpp"

#include <algorithm>

namespace {

// Five columns per glyph, least significant bit at the top.
using Glyph = std::array<std::uint8_t, 5>;
constexpr Glyph kLetters[] = {
    {0x7e, 0x11, 0x11, 0x11, 0x7e},  // A
    {0x7f, 0x49, 0x49, 0x49, 0x36},  // B
    {0x3e, 0x41, 0x41, 0x41, 0x22},  // C
    {0x7f, 0x41, 0x41, 0x22, 0x1c},  // D
    {0x7f, 0x49, 0x49, 0x49, 0x41},  // E
    {0x7f, 0x09, 0x09, 0x09, 0x01},  // F
    {0x3e, 0x41, 0x49, 0x49, 0x7a},  // G
    {0x7f, 0x08, 0x08, 0x08, 0x7f},  // H
    {0x00, 0x41, 0x7f, 0x41, 0x00},  // I
    {0x30, 0x40, 0x40, 0x40, 0x3f},  // J
    {0x7f, 0x08, 0x14, 0x22, 0x41},  // K
    {0x7f, 0x40, 0x40, 0x40, 0x40},  // L
    {0x7f, 0x02, 0x0c, 0x02, 0x7f},  // M
    {0x7f, 0x04, 0x08, 0x10, 0x7f},  // N
    {0x3e, 0x41, 0x41, 0x41, 0x3e},  // O
    {0x7f, 0x09, 0x09, 0x09, 0x06},  // P
    {0x3e, 0x41, 0x51, 0x21, 0x5e},  // Q
    {0x7f, 0x09, 0x19, 0x29, 0x46},  // R
    {0x26, 0x49, 0x49, 0x49, 0x32},  // S
    {0x01, 0x01, 0x7f, 0x01, 0x01},  // T
    {0x3f, 0x40, 0x40, 0x40, 0x3f},  // U
    {0x1f, 0x20, 0x40, 0x20, 0x1f},  // V
    {0x7f, 0x20, 0x18, 0x20, 0x7f},  // W
    {0x63, 0x14, 0x08, 0x14, 0x63},  // X
    {0x07, 0x08, 0x70, 0x08, 0x07},  // Y
    {0x61, 0x51, 0x49, 0x45, 0x43},  // Z
};
constexpr Glyph kDigits[] = {
    {0x3e, 0x51, 0x49, 0x45, 0x3e},  // 0
    {0x00, 0x42, 0x7f, 0x40, 0x00},  // 1
    {0x62, 0x51, 0x49, 0x49, 0x46},  // 2
    {0x22, 0x41, 0x49, 0x49, 0x36},  // 3
    {0x18, 0x14, 0x12, 0x7f, 0x10},  // 4
    {0x2f, 0x49, 0x49, 0x49, 0x31},  // 5
    {0x3e, 0x49, 0x49, 0x49, 0x32},  // 6
    {0x01, 0x61, 0x11, 0x09, 0x07},  // 7
    {0x36, 0x49, 0x49, 0x49, 0x36},  // 8
    {0x26, 0x49, 0x49, 0x49, 0x3e},  // 9
};
constexpr std::size_t kCellWidth = 6;
constexpr std::size_t kColumns = oled::kWidth / kCellWidth;

Glyph glyph_for(char character)
{
    if (character >= 'a' && character <= 'z') {
        character = static_cast<char>(character - 'a' + 'A');
    }
    if (character >= 'A' && character <= 'Z') {
        return kLetters[character - 'A'];
    }
    if (character >= '0' && character <= '9') {
        return kDigits[character - '0'];
    }
    switch (character) {
    case '*': return {0x14, 0x08, 0x3e, 0x08, 0x14};
    case '<': return {0x08, 0x14, 0x22, 0x41, 0x00};
    case '>': return {0x00, 0x41, 0x22, 0x14, 0x08};
    case '/': return {0x20, 0x10, 0x08, 0x04, 0x02};
    case '-': return {0x08, 0x08, 0x08, 0x08, 0x08};
    case '.': return {0x00, 0x60, 0x60, 0x00, 0x00};
    case ',': return {0x00, 0x40, 0x30, 0x00, 0x00};
    case '%': return {0x43, 0x33, 0x08, 0x66, 0x61};
    case '!': return {0x00, 0x00, 0x5f, 0x00, 0x00};
    case ' ': return {};
    default:  return {0x02, 0x01, 0x59, 0x09, 0x06};  // Question mark.
    }
}

void draw_character(oled::Frame::value_type& row, std::size_t column, char character)
{
    const Glyph glyph = glyph_for(character);
    auto cell = row.begin() + column * kCellWidth;
    *std::copy(glyph.begin(), glyph.end(), cell) = 0;
}

}  // namespace

void oled::draw_text(Frame& frame, std::size_t x, std::size_t y, std::string_view text,
                     std::size_t scale)
{
    if (scale == 2) {
        for (char character : text) {
            for (const auto bits : glyph_for(character)) {
                for (std::size_t row = 0; row < 7; ++row) {
                    if (bits & (1U << row)) {
                        invert_rect(frame, x, y + row * 2, 2, 2);
                    }
                }
                x += 2;
            }
            x += 2;
        }
        return;
    }
    if (y >= kPages * 8) {
        return;
    }
    const auto page = y / 8;
    const auto shift = y % 8;
    for (char character : text) {
        for (const auto bits : glyph_for(character)) {
            if (x >= kWidth) {
                return;
            }
            frame[page][x] |= bits << shift;
            if (shift && page + 1 < kPages) {
                frame[page + 1][x] |= bits >> (8 - shift);
            }
            ++x;
        }
        ++x;
    }
}

void oled::invert_rect(Frame& frame, std::size_t x, std::size_t y, std::size_t width,
                      std::size_t height)
{
    for (auto row = y; row < std::min(y + height, kPages * 8); ++row) {
        for (auto column = x; column < std::min(x + width, kWidth); ++column) {
            frame[row / 8][column] ^= 1U << (row % 8);
        }
    }
}

void oled::draw_wrapped(Frame& frame, std::size_t page, std::string_view text)
{
    std::size_t column = 0;
    while (!text.empty() && page < frame.size()) {
        if (text.front() == '\n') {
            ++page;
            column = 0;
            text.remove_prefix(1);
            continue;
        }

        const auto start = text.find_first_not_of(" \t\r");
        if (start == std::string_view::npos) {
            return;
        }
        text.remove_prefix(start);
        if (text.front() == '\n') {
            continue;
        }

        auto word = text.substr(0, text.find_first_of(" \t\r\n"));
        text.remove_prefix(word.size());
        if (column != 0 && word.size() >= kColumns - column) {
            ++page;
            column = 0;
        }
        if (column != 0) {
            draw_character(frame[page], column++, ' ');
        }

        // A word wider than the full display continues on the next page.
        for (char character : word) {
            if (column == kColumns) {
                ++page;
                column = 0;
            }
            if (page == frame.size()) {
                return;
            }
            draw_character(frame[page], column++, character);
        }
    }
}
