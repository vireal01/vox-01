#pragma once

#include "esp_err.h"
#include "pcm_audio.hpp"
#include "synthesis_config.hpp"

namespace speech {

inline constexpr std::size_t kMaxSamples = 160'000;

// Call from one producer task. On success, audio borrows the caller's storage.
esp_err_t synthesize(const char* phrase, std::span<std::int16_t> storage, PcmAudio& audio);

// Takes plain text. Out-of-range or unrepresentable settings return ESP_ERR_INVALID_ARG.
esp_err_t synthesize(const char* phrase, std::span<std::int16_t> storage, PcmAudio& audio,
                     SynthesisConfig config);

}  // namespace speech
