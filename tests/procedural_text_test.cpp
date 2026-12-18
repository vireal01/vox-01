#include "text/procedural.hpp"

#include <algorithm>
#include <cassert>
#include <deque>
#include <set>
#include <string>

using namespace text_generator;

static void check_phrase(const PhraseResult& result) {
    assert(result.status == Status::ok);
    const auto end = std::find(result.text.begin(), result.text.end(), '\0');
    assert(end != result.text.end());
    const std::string phrase(result.text.begin(), end);
    assert(phrase.size() >= 2 && phrase.size() <= 60);
    assert(phrase.front() >= 'A' && phrase.front() <= 'Z');
    assert(phrase.back() == '.' || phrase.back() == '?');
    assert(phrase.find("  ") == std::string::npos);
    for (size_t i = 1; i + 1 < phrase.size(); ++i) {
        assert((phrase[i] >= 'a' && phrase[i] <= 'z') || phrase[i] == ' ');
    }
    assert(result.word_count == std::count(phrase.begin(), phrase.end(), ' ') + 1);
    assert(result.syllables_hint > 0);
    assert((result.template_id != 0) == (result.source == Source::grammar));
}

int main() {
    for (const auto topic : {PackId::cyberpunk, PackId::ai, PackId::glitch, PackId::space}) {
        Generator mixed(42), same_seed(42), other_seed(43);
        std::deque<Phrase> recent;
        std::set<Phrase> unique;
        bool seed_matters = false;
        int grammar_count = 0;
        for (int i = 0; i < 1000; ++i) {
            const auto result = mixed.generate({topic});
            check_phrase(result);
            const auto same = same_seed.generate({topic});
            assert(result.text == same.text && result.source == same.source);
            assert(result.template_id == same.template_id);
            seed_matters |= result.text != other_seed.generate({topic}).text;
            assert(!result.repeated);
            assert(std::find(recent.begin(), recent.end(), result.text) == recent.end());
            recent.push_back(result.text);
            if (recent.size() > 4) {
                recent.pop_front();
            }
            unique.insert(result.text);
            grammar_count += result.source == Source::grammar;
        }
        assert(seed_matters && unique.size() > 100);
        assert(grammar_count > 500 && grammar_count < 850);

        for (const auto mode : {Mode::bank, Mode::grammar}) {
            Generator generator(7);
            for (int i = 0; i < 100; ++i) {
                const auto phrase = generator.generate({topic, mode});
                check_phrase(phrase);
                assert(phrase.source == (mode == Mode::bank ? Source::bank : Source::grammar));
            }
        }

        Generator limits(0);
        const auto two = limits.fallback({topic, Mode::grammar, 1, 2, 4});
        check_phrase(two);
        assert(two.source == Source::fallback && two.word_count <= 2 && two.syllables_hint <= 4);
        const auto five = limits.generate({topic, Mode::mixed, 1, 5});
        check_phrase(five);
        assert(five.word_count <= 5);
        assert(limits.generate({topic, Mode::mixed, 1, 1, 1}).status == Status::no_fit);
        assert(limits.generate({topic, Mode::mixed, 6, 3}).status == Status::invalid_request);
        assert(limits.generate({topic, static_cast<Mode>(99)}).status == Status::invalid_request);
    }

    Generator limited(13);
    const PhraseRequest one{PackId::glitch, Mode::bank, 1, 1, 2};
    const auto first = limited.generate(one);
    const auto second = limited.generate(one);
    assert(first.source == Source::bank && !first.repeated);
    assert(second.source == Source::fallback && second.repeated && first.text == second.text);
    assert(limited.generate({static_cast<PackId>(99)}).status == Status::invalid_request);
}
