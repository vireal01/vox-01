#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace cmu_diphone {
struct Result {
    enum class Error { none, invalid_bank, invalid_text, missing_pair, overflow };
    Error error = Error::invalid_bank;
    std::size_t samples = 0;
};
// 16 kHz mono PCM16, borrowed storage. The bank must remain valid during call.
Result render(std::span<const std::uint8_t> bank, std::string_view text,
              std::span<std::int16_t> output);
}
