#pragma once

#include <cstdint>

#include "esp_err.h"
#include "pcm_audio.hpp"
#include "text/tinystories.hpp"

namespace phrase_bank {

struct PreparedPhrase {
    tinystories::Phrase text{};
    PcmAudio audio{};
    std::uint32_t id = 0;
};

// Call from the app task. Start warming up two entries at boot.
esp_err_t start();
const PreparedPhrase* preview();

// Take the oldest ready entry and request its replacement. A returned
// phrase remains valid until the next successful take.
const PreparedPhrase* take_next();

}  // namespace phrase_bank
