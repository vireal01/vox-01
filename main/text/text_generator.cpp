#include "text_generator.hpp"

#include "procedural.hpp"

#ifdef ESP_PLATFORM
#include "esp_random.h"
#endif

namespace {

constexpr auto pack(topics::Topic topic)
{
    return static_cast<text_generator::PackId>(topics::index(topic));
}

std::uint32_t seed()
{
#ifdef ESP_PLATFORM
    return esp_random();
#else
    return 0x564f5831;
#endif
}

}  // namespace

text_generator::Phrase text_generator::fallback_phrase(topics::Topic topic, std::size_t sequence)
{
    Generator generator(static_cast<std::uint32_t>(sequence) * 0x9e3779b9u);
    return generator.fallback({pack(topic)}).text;
}

text_generator::Phrase text_generator::generate_phrase(topics::Topic topic, std::uint8_t max_words)
{
    // Only the phrase producer calls this. Keep its recent phrase history.
    static Generator generator(seed());
    return generator.generate({pack(topic), Mode::mixed, 1, max_words}).text;
}
