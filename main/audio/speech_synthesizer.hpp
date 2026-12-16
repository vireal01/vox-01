#pragma once

#include "esp_err.h"
#include "pcm_audio.hpp"

namespace speech {

// Called by the application task. The engine is started on first use.
// On success, updates audio with samples valid until the next successful
// synthesis. A failed synthesis leaves the previous result available.
esp_err_t synthesize(const char* phrase, PcmAudio& audio);

}  // namespace speech
