#pragma once

#include <cstdint>
#include <span>

namespace voice {

// Run the two Voice Lab stages at 16 kHz, keeping the original frame count.
bool apply_panel_fx(std::span<std::int16_t> pcm);

}
