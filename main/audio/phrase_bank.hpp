#pragma once

#include <cstdint>

#include "esp_err.h"
#include "pcm_audio.hpp"
#include "text/tinystories.hpp"
#include "text/topic.hpp"

namespace phrase_bank {

struct PreparedPhrase {
    tinystories::Phrase text{};
    PcmAudio audio{};
    std::uint32_t id = 0;
};

// App-task API. Start warming up two entries for the default topic.
esp_err_t start();
bool select_topic(topics::Topic topic);
std::size_t ready_count();

// Take the oldest ready entry and request its replacement. A returned
// phrase remains valid until release_current() or the next successful take.
const PreparedPhrase* take_next();
void release_current();

}  // namespace phrase_bank
