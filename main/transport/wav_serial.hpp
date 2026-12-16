#pragma once

#include "esp_err.h"
#include "audio/pcm_audio.hpp"

namespace wav_serial {

esp_err_t initialize();
bool download_in_progress();

// Polls UART0 without waiting for input. Keep audio valid and unchanged
// until the current download finishes.
void poll(PcmAudio audio);

}  // namespace wav_serial
