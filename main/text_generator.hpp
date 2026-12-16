#pragma once

#include <span>

namespace text_generator {

// Fixed English phrases until a template generator is available.
std::span<const char* const> sample_phrases();

}  // namespace text_generator
