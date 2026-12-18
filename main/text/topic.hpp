#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace topics {

enum class Topic : std::size_t {
    cyberpunk, ai, glitch, space,
};

inline constexpr std::size_t kPerPage = 8;
inline constexpr std::array<std::string_view, 4> kNames{
    "Cyberpunk", "AI", "Glitch", "Space",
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
