#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace oled::eye_art {
struct Pupil { std::uint8_t y; std::array<std::uint8_t,3> x; std::array<std::uint8_t,2> rows; };
template <std::size_t Width> struct EyeAsset { std::uint8_t x; std::uint8_t page; std::array<std::uint8_t,Width> background; std::array<Pupil,2> pupils; };
inline constexpr EyeAsset<21> pico{56, 3, {64, 64, 64, 97, 51, 30, 12, 0, 0, 192, 0, 0, 0, 0, 15, 27, 32, 96, 64, 192, 64}, {Pupil{26, {56, 57, 58}, {1, 1}}, Pupil{26, {73, 74, 75}, {3, 2}}}};
inline constexpr EyeAsset<42> formant{42, 2, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 131, 127, 16, 16, 8, 12, 4, 4, 6, 2, 2, 15, 120, 96, 192, 128, 128, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {Pupil{20, {42, 46, 50}, {3, 3}}, Pupil{17, {70, 76, 82}, {3, 3}}}};
inline constexpr EyeAsset<30> psola{48, 2, {128, 0, 0, 0, 0, 0, 0, 128, 195, 126, 0, 0, 128, 240, 56, 96, 128, 0, 0, 63, 96, 192, 128, 128, 0, 0, 0, 0, 0, 0}, {Pupil{19, {48, 51, 54}, {3, 2}}, Pupil{17, {70, 73, 76}, {3, 3}}}};
} // namespace oled::eye_art
