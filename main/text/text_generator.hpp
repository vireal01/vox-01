#pragma once

#include <span>

#include "tinystories.hpp"

namespace text_generator {

// Fixed English phrases until a template generator is available.
std::span<const char* const> sample_phrases();

// An empty phrase selects the built-in samples.
bool llm_enabled();
tinystories::Phrase generate_phrase();

}  // namespace text_generator
