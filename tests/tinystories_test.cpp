#include <cassert>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "text/tinystories.hpp"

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
    assert(!model->generate(1).phrase.front());
    assert(model->load(weights, vocabulary));

    std::set<std::string> phrases;
    for (std::uint32_t seed = 0; seed < 32; ++seed) {
        const auto generated = model->generate(seed * 100'003u);
        assert(generated.steps > 5 && generated.steps <= 32);
        assert(generated.sampled == generated.steps - 5);
        assert(generated.phrase.back() == '\0');
        const std::string phrase(generated.phrase.data());
        assert(phrase.starts_with("The little bird"));
        assert(phrase.find_first_not_of(
                   " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-,.!?") ==
               std::string::npos);
        assert(phrase.ends_with('.') || phrase.ends_with('?') || phrase.ends_with('!'));
        phrases.insert(phrase);
    }
    assert(phrases.size() >= 4);
    const auto first = model->generate(2026);
    model->generate(37);
    assert(first.phrase == model->generate(2026).phrase);
    std::cout << phrases.size() << " distinct phrases from 32 seeds; example: "
              << first.phrase.data() << '\n';
}
