#include "text/procedural.hpp"

#include <cstring>

namespace text_generator {
namespace {

enum class Slot : uint8_t {
    adjective, plural_or_mass, singular_or_mass, verb, object, status,
    subject, action, place, the, beyond, inside, where_is
};

struct Word {
    const char* text;
    const char* plural;
    uint8_t syllables;
    uint8_t plural_syllables;
    uint16_t tags;
};

struct Template {
    uint16_t id;
    uint8_t weight;
    bool question;
    std::array<Slot, 4> slots;
    uint8_t size;
};

struct BankEntry {
    const char* text;
    uint8_t syllables;
    uint8_t weight;
    bool fallback;
};

template<typename T>
struct Table {
    const T* entries;
    size_t size;
};

struct Pack {
    Table<Word> adjectives, nouns, verbs, statuses, subjects, actions, places;
    Table<Template> templates;
    Table<BankEntry> bank;
};

#include <procedural_packs.hpp>

template<typename T, typename Draw, typename Weight>
const T* weighted(Table<T> table, Draw draw, Weight weight) {
    uint32_t total = 0;
    for (size_t i = 0; i < table.size; ++i) {
        total += weight(table.entries[i]);
    }
    if (total == 0) {
        return nullptr;
    }
    auto index = draw(total);
    for (size_t i = 0; i < table.size; ++i) {
        auto share = weight(table.entries[i]);
        if (index < share) {
            return &table.entries[i];
        }
        index -= share;
    }
    return nullptr;
}

bool fits(const PhraseRequest& request, const PhraseResult& result) {
    return result.status == Status::ok && result.word_count >= request.min_words
        && result.word_count <= request.max_words
        && (request.max_syllables_hint == 0 || result.syllables_hint <= request.max_syllables_hint);
}

PhraseResult bank_phrase(const BankEntry& entry, Source source) {
    PhraseResult result;
    std::strcpy(result.text.data(), entry.text);
    result.source = source;
    result.syllables_hint = entry.syllables;
    result.word_count = 1;
    for (const char* ch = entry.text; *ch; ++ch) {
        result.word_count += *ch == ' ';
    }
    result.status = Status::ok;
    return result;
}

template<typename Draw>
PhraseResult expand(const Pack& pack, const Template& pattern, Draw draw) {
    PhraseResult result;
    unsigned syllables = 0;
    size_t length = 0;
    uint16_t accepts = 0;
    for (size_t i = 0; i < pattern.size; ++i) {
        const auto slot = pattern.slots[i];
        Table<Word> words{};
        const char* token = nullptr;
        unsigned hint = 0;
        switch (slot) {
        case Slot::adjective: words = pack.adjectives; break;
        case Slot::plural_or_mass:
        case Slot::singular_or_mass:
        case Slot::object: words = pack.nouns; break;
        case Slot::verb: words = pack.verbs; break;
        case Slot::status: words = pack.statuses; break;
        case Slot::subject: words = pack.subjects; break;
        case Slot::action: words = pack.actions; break;
        case Slot::place: words = pack.places; break;
        case Slot::the: token = "the"; hint = 1; break;
        case Slot::beyond: token = "beyond"; hint = 2; break;
        case Slot::inside: token = "inside"; hint = 2; break;
        case Slot::where_is: token = "where is"; hint = 2; break;
        }
        if (!token) {
            const auto* word = weighted(words, draw, [&](const Word& candidate) {
                return slot != Slot::object || (accepts & candidate.tags) != 0 ? 1u : 0u;
            });
            if (!word) {
                return {};
            }
            const bool plural = slot == Slot::plural_or_mass && word->plural;
            token = plural ? word->plural : word->text;
            hint = plural ? word->plural_syllables : word->syllables;
            if (slot == Slot::verb) {
                accepts = word->tags;
            }
        }
        const size_t token_length = std::strlen(token);
        if (length + (i != 0) + token_length + 1 >= result.text.size()) {
            return {};
        }
        if (i != 0) {
            result.text[length++] = ' ';
        }
        std::memcpy(result.text.data() + length, token, token_length);
        length += token_length;
        ++result.word_count;
        for (const char* ch = token; *ch; ++ch) {
            result.word_count += *ch == ' ';
        }
        syllables += hint;
    }
    if (syllables > UINT8_MAX) {
        return {};
    }
    result.text[0] = static_cast<char>(result.text[0] - 'a' + 'A');
    result.text[length] = pattern.question ? '?' : '.';
    result.syllables_hint = static_cast<uint8_t>(syllables);
    result.template_id = pattern.id;
    result.source = Source::grammar;
    result.status = Status::ok;
    return result;
}

}

Generator::Generator(uint32_t seed) : random_state_(seed) {}

uint32_t Generator::choose(uint32_t count) {
    random_state_ = random_state_ * 1664525u + 1013904223u;
    return static_cast<uint32_t>((static_cast<uint64_t>(random_state_) * count) >> 32);
}

bool Generator::History::contains(const Phrase& phrase) const {
    for (const auto& previous : phrases) {
        if (previous == phrase) {
            return true;
        }
    }
    return false;
}

void Generator::History::remember(const Phrase& phrase) {
    if (!contains(phrase)) {
        phrases[next] = phrase;
        next = (next + 1) % phrases.size();
    }
}

PhraseResult Generator::generate(const PhraseRequest& request) {
    return run(request, false);
}

PhraseResult Generator::fallback(const PhraseRequest& request) {
    return run(request, true);
}

PhraseResult Generator::run(const PhraseRequest& request, bool fallback_only) {
    const auto index = static_cast<size_t>(request.topic);
    if (index >= std::size(packs)
        || (request.mode != Mode::mixed && request.mode != Mode::bank && request.mode != Mode::grammar)
        || request.min_words == 0 || request.min_words > request.max_words) {
        PhraseResult invalid;
        invalid.status = Status::invalid_request;
        return invalid;
    }

    auto& history = history_[index];
    const auto& pack = packs[index];
    auto draw = [this](uint32_t count) { return choose(count); };
    auto select_bank = [&](Source source, bool allow_recent) {
        const auto* entry = weighted(pack.bank, draw, [&](const BankEntry& candidate) {
            if (source == Source::fallback && !candidate.fallback) {
                return 0u;
            }
            const auto phrase = bank_phrase(candidate, source);
            return fits(request, phrase) && (allow_recent || !history.contains(phrase.text))
                ? static_cast<unsigned>(candidate.weight) : 0u;
        });
        return entry ? bank_phrase(*entry, source) : PhraseResult{};
    };
    auto accept = [&](PhraseResult phrase) {
        phrase.repeated = history.contains(phrase.text);
        history.remember(phrase.text);
        return phrase;
    };

    if (!fallback_only) {
        const bool grammar_first = request.mode == Mode::grammar
            || (request.mode == Mode::mixed && draw(10) < 7);
        for (unsigned attempt = 0; attempt < 8; ++attempt) {
            const bool grammar = request.mode == Mode::mixed && attempt >= 4 ? !grammar_first : grammar_first;
            if (!grammar) {
                const auto phrase = select_bank(Source::bank, false);
                if (phrase.status == Status::ok) {
                    return accept(phrase);
                }
                if (request.mode == Mode::bank) {
                    break;
                }
                continue;
            }
            const auto* pattern = weighted(pack.templates, draw, [](const Template& entry) {
                return entry.weight;
            });
            const auto phrase = expand(pack, *pattern, draw);
            if (fits(request, phrase) && !history.contains(phrase.text)) {
                return accept(phrase);
            }
        }
    }

    auto phrase = select_bank(Source::fallback, false);
    if (phrase.status == Status::ok) {
        return accept(phrase);
    }
    phrase = select_bank(Source::fallback, true);
    if (phrase.status != Status::ok && !fallback_only && request.mode != Mode::grammar) {
        phrase = select_bank(Source::bank, true);
    }
    return phrase.status == Status::ok ? accept(phrase) : phrase;
}

}
