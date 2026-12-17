#pragma once

#include <string_view>

#include "esp_err.h"
#include "audio/pcm_audio.hpp"

namespace wav_serial {

esp_err_t initialize();
bool download_in_progress();

using RecordingProvider = PcmAudio (*)(std::string_view selector);

// Polls the serial console without waiting for input. An optional provider
// handles VOX_GET_WAV with a selector. Keep any selected PCM storage valid
// and unchanged until the download finishes.
void poll(PcmAudio audio, RecordingProvider provide_recording = nullptr);

}  // namespace wav_serial
