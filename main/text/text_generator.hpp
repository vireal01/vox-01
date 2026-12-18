#pragma once

#include <cstdint>

#include "phrase.hpp"
#include "topic.hpp"

namespace text_generator {

Phrase fallback_phrase(topics::Topic topic, std::size_t sequence);

// Called by the phrase producer. An empty result selects a topical fallback.
Phrase generate_phrase(topics::Topic topic, std::uint8_t max_words = 5);

}  // namespace text_generator
