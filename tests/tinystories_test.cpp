#include <algorithm>
#include <cassert>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "text/text_generator.hpp"

namespace {

void check_result(const tinystories::Generation& generated)
{
    assert(generated.context <= tinystories::kContext - tinystories::kMaxTurnTokens);
    assert(generated.steps == generated.context - 1 + generated.sampled);
    assert(generated.sampled > 0 && generated.sampled <= tinystories::kMaxTurnTokens);
    assert(generated.phrase.back() == '\0');
    const std::string phrase(generated.phrase.data());
    assert(!phrase.empty());
    assert(phrase.front() >= 'A' && phrase.front() <= 'Z');
    assert(phrase.find_first_not_of(
               " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-,.!?") ==
           std::string::npos);
    assert(phrase.ends_with('.') || phrase.ends_with('?') || phrase.ends_with('!'));
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::cerr << "usage: tinystories_test stories260K.bin tok512.bin\n";
        return 2;
    }
    std::ifstream checkpoint(argv[1], std::ios::binary);
    std::ifstream tokenizer(argv[2], std::ios::binary);
    assert(checkpoint && tokenizer);

    std::vector<float> weights(tinystories::kCheckpointBytes / sizeof(float));
    checkpoint.read(reinterpret_cast<char*>(weights.data()), tinystories::kCheckpointBytes);
    assert(checkpoint && checkpoint.peek() == std::char_traits<char>::eof());
    const std::string vocabulary{std::istreambuf_iterator<char>{tokenizer}, {}};

    auto model = std::make_unique<tinystories::Model>();
    assert(!model->load(std::span(weights).first(7), vocabulary));
    assert(!model->load(weights, std::string_view(vocabulary).substr(0, vocabulary.size() - 1)));
    tinystories::Story invalid;
    assert(!model->generate(invalid, 1).phrase.front());
    assert(model->load(weights, vocabulary));

    std::set<std::string> phrases;
    for (std::uint32_t seed = 0; seed < 32; ++seed) {
        tinystories::Story fresh;
        const auto generated = model->generate(fresh, seed * 100'003u);
        check_result(generated);
        assert(generated.context == 6 && generated.dropped == 0);
        const std::string phrase(generated.phrase.data());
        assert(phrase.starts_with("The little bird"));
        phrases.insert(phrase);
    }
    assert(phrases.size() >= 4);

    for (std::size_t index = 0; index < topics::kNames.size(); ++index) {
        const auto topic = static_cast<topics::Topic>(index);
        const auto opening = text_generator::topic_opening(topic);
        tinystories::Story topical;
        const auto generated = model->generate(topical, 2026, nullptr, opening);
        check_result(generated);
        assert(std::string_view(generated.phrase.data()).starts_with(opening));
    }

    tinystories::Story story;
    const auto first = model->generate(story, 2026);
    auto copied = story;
    const auto second = model->generate(story, 37);
    check_result(second);
    assert(second.context > first.context);
    assert(second.phrase != first.phrase);
    // Reinitializing inference leaves the independent token history usable.
    assert(model->load(weights, vocabulary));
    assert(second.phrase == model->generate(copied, 37).phrase);
    std::cout << first.phrase.data() << ' ' << second.phrase.data() << '\n';

    bool evicted = false;
    unsigned longest = 0;
    for (std::uint32_t turn = 0; turn < 24; ++turn) {
        const auto next = model->generate(story, turn * 1664525u);
        check_result(next);
        evicted |= next.dropped > 0;
        longest = std::max(longest, next.steps);
    }
    assert(evicted);
    assert(longest >= 100);
    auto reset = tinystories::Story{};
    assert(first.phrase == model->generate(reset, 2026).phrase);
    std::cout << phrases.size() << " distinct openings; story evicted old sentences at "
              << longest << " maximum forward passes\n";
}
