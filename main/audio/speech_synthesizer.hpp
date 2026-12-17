#pragma once

#include "esp_err.h"
#include "pcm_audio.hpp"

namespace speech {

inline constexpr std::size_t kMaxSamples = 160'000;

struct SynthesisConfig {
    // All values are percentages of the plain-text engine defaults.
    int pitch_percent = 100;
    int rate_percent = 100;
    int gain_percent = 100;

    constexpr bool valid() const
    {
        return pitch_percent >= 50 && pitch_percent <= 200 &&
               rate_percent >= 20 && rate_percent <= 500 &&
               gain_percent >= 0 && gain_percent <= 1000 && gain_percent % 2 == 0;
    }
};

// Call from one producer task. On success, audio borrows the caller's storage.
esp_err_t synthesize(const char* phrase, std::span<std::int16_t> storage, PcmAudio& audio);

// Takes plain text. Out-of-range or unrepresentable settings return ESP_ERR_INVALID_ARG.
esp_err_t synthesize(const char* phrase, std::span<std::int16_t> storage, PcmAudio& audio,
                     SynthesisConfig config);

}  // namespace speech
