#pragma once

#include "esp_err.h"
#include "prepared_fifo.hpp"

namespace phrase_bank {

// App-task API. Start warming up two entries for the default topic.
esp_err_t start();
bool select(topics::Topic topic, voice::PresetId preset, voice::Engine engine = voice::Engine::pico);
Selection selection();
std::size_t ready_count();

// Take the oldest ready entry and request its replacement. A returned
// phrase remains valid until release_current() or the next successful take.
const PreparedPhrase* take_next();
void release_current();

}  // namespace phrase_bank
