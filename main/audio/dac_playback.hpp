#pragma once

#include "esp_err.h"
#include "pcm_audio.hpp"

namespace dac_playback {

// Start silent I²S clocks at boot so the DAC can lock before the first press.
esp_err_t initialize();

// Called by the app task. Plays one borrowed 16 kHz mono PCM buffer through
// the PCM5102A and waits for the audio to leave the DMA ring.
esp_err_t play(PcmAudio audio);

}  // namespace dac_playback
