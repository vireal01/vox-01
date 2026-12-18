#include "audio/experiment_engine.hpp"

#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>

std::vector<std::uint8_t> read(const char* path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

int main(int argc, char** argv) {
    assert(argc == 4);
    const auto weights = read(argv[1]);
    const auto dictionary = read(argv[2]);
    const auto g2p = read(argv[3]);
    const voice_experiment::TinyAssets assets{weights, dictionary, g2p};
    std::vector<std::int16_t> output(160'000);
    using namespace voice_experiment;
    static_assert(!capabilities(Engine::tiny).pitch && capabilities(Engine::tiny).rate);
    static_assert(capabilities(Engine::psola).individual_phonemes);
    auto tiny = render(Engine::tiny, "Hello world.", {}, output, assets);
    assert(tiny.ok && tiny.samples > 1000);
    auto formant = render(Engine::formant, "Hello world.", {}, output);
    auto psola = render(Engine::psola, "Hello world.", {}, output);
    assert(formant.ok && psola.ok);
}
