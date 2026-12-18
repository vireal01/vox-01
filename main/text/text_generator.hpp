#pragma once

#include <cstdint>

#include "tinystories.hpp"
#include "topic.hpp"

namespace text_generator {

std::string_view topic_opening(topics::Topic topic);
tinystories::Phrase fallback_phrase(topics::Topic topic, std::size_t sequence);

// Called by the phrase producer. An empty result selects a topical fallback.
tinystories::Phrase generate_phrase(topics::Topic topic, std::uint8_t max_words = 5);

}  // namespace text_generator
