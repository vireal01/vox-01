#pragma once

#include "text/phrase.hpp"

#include <cstdint>

namespace text_generator {

enum class PackId : uint8_t { cyberpunk, ai, glitch, space };
enum class Mode : uint8_t { mixed, bank, grammar };
enum class Source : uint8_t { bank, grammar, fallback };
enum class Status : uint8_t { ok, no_fit, invalid_request };

struct PhraseRequest {
    PackId topic;
    Mode mode = Mode::mixed;
    uint8_t min_words = 1;
    uint8_t max_words = 5;
    uint8_t max_syllables_hint = 0;
};

struct PhraseResult {
    Phrase text{};
    Source source = Source::fallback;
    uint8_t word_count = 0;
    uint8_t syllables_hint = 0;
    Status status = Status::no_fit;
    uint16_t template_id = 0;
    bool repeated = false;
};

class Generator {
public:
    explicit Generator(uint32_t seed);
    PhraseResult generate(const PhraseRequest& request);
    PhraseResult fallback(const PhraseRequest& request);

private:
    struct History {
        std::array<Phrase, 4> phrases{};
        uint8_t next = 0;
        bool contains(const Phrase& phrase) const;
        void remember(const Phrase& phrase);
    };

    uint32_t random_state_;
    std::array<History, 4> history_{};

    uint32_t choose(uint32_t count);
    PhraseResult run(const PhraseRequest& request, bool fallback_only);
};

}
