#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace topics {

enum class Topic : std::size_t {
    water, air, cold, heat, light, darkness, stone, fire,
    time, memory, silence, noise, space, dream, shadow, void_,
};

inline constexpr std::size_t kPerPage = 8;
inline constexpr std::array<std::string_view, 16> kNames{
    "Water", "Air", "Cold", "Heat", "Light", "Darkness", "Stone", "Fire",
    "Time", "Memory", "Silence", "Noise", "Space", "Dream", "Shadow", "Void",
};

constexpr std::size_t index(Topic topic)
{
    return static_cast<std::size_t>(topic);
}

constexpr std::string_view name(Topic topic)
{
    return kNames[index(topic)];
}

}  // namespace topics
