#include "text_generator.hpp"

std::span<const char* const> text_generator::sample_phrases()
{
    static constexpr const char* phrases[] = {
        "Hardware bring-up ready. Press BOOT to change the phrase.",
        "Patch cables are the shortest path between two ideas.",
        "Every voice starts with a little bit of air.",
        "Signal check complete. The next patch is yours.",
    };
    return phrases;
}
