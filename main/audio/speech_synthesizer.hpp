#pragma once

#include "esp_err.h"
#include "pcm_audio.hpp"

namespace speech {

inline constexpr std::size_t kMaxSamples = 160'000;

// Call from one producer task. On success, audio borrows the caller's storage.
esp_err_t synthesize(const char* phrase, std::span<std::int16_t> storage, PcmAudio& audio);

}  // namespace speech
