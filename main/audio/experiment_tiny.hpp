#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace voice_experiment {

struct TinyAssets {
    std::span<const std::uint8_t> weights;
    std::span<const std::uint8_t> dictionary;
    std::span<const std::uint8_t> dictionary_model;
};

struct TinyResult {
    bool ok = false;
    std::size_t samples = 0;
};

// The caller supplies the pinned 16 kHz voice assets and a bounded PCM buffer.
// Rate is supported via length scale; independent pitch is not supported.
TinyResult render_tiny(TinyAssets assets, std::string_view text, float rate,
                       std::span<std::int16_t> output);

}  // namespace voice_experiment
