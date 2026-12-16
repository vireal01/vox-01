#pragma once

#include "esp_err.h"
#include "pcm_audio.hpp"

namespace dac_playback {

// Called by the app task. Plays one borrowed 16 kHz mono PCM buffer through
// the PCM5102A and waits for the audio to leave the DMA ring.
esp_err_t play(PcmAudio audio);

}  // namespace dac_playback
