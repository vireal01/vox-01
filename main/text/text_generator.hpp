#pragma once

#include <span>

#include "tinystories.hpp"

namespace text_generator {

// Fixed English phrases until a template generator is available.
std::span<const char* const> sample_phrases();

// Called by the phrase producer. An empty result selects a built-in sample.
tinystories::Phrase generate_phrase();

}  // namespace text_generator
