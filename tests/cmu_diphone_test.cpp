#include "audio/cmu_diphone.hpp"
#include <cassert>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<std::uint8_t> bank{std::istreambuf_iterator<char>(input), {}};
    assert(!bank.empty());
    std::vector<std::int16_t> pcm(160'000);
    using cmu_diphone::Result;
    for (const char* text : {"Hello world.", "The water remembers everything.", "Where does the reflection disappear?"}) {
        const auto result = cmu_diphone::render(bank, text, pcm);
        assert(result.error == Result::Error::none && result.samples > 1000);
    }
    std::int16_t small[2]{};
    assert(cmu_diphone::render(bank, "Hello world.", small).error == Result::Error::overflow);
    assert(cmu_diphone::render({}, "Hello", pcm).error == Result::Error::invalid_bank);
    assert(cmu_diphone::render(bank, "", pcm).error == Result::Error::invalid_text);
    bank[0] = 0;
    assert(cmu_diphone::render(bank, "Hello", pcm).error == Result::Error::invalid_bank);
}
