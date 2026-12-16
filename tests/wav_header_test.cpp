#include "transport/wav_header.hpp"

#include <array>
#include <bit>
#include <cstdint>

constexpr auto header = wav::make_header(16'000, 4);
constexpr std::array<std::uint8_t, 44> expected{
    'R', 'I', 'F', 'F', 40, 0, 0, 0,
    'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
    1, 0, 1, 0, 0x80, 0x3e, 0, 0, 0x00, 0x7d, 0, 0,
    2, 0, 16, 0, 'd', 'a', 't', 'a', 4, 0, 0, 0,
};
static_assert(std::bit_cast<decltype(expected)>(header) == expected);
static_assert(wav::make_header(48'000, 4).byte_rate == 96'000);

int main() {}
