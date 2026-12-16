#pragma once

#include <cstdint>
#include <span>

// A borrowed view of mono signed 16-bit PCM.
struct PcmAudio {
    std::span<const std::int16_t> samples{};
    std::uint32_t sample_rate_hz = 0;
};
