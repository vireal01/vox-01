#include "audio/experiment_tools.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace {
struct State {
    std::size_t controls = 0;
    std::size_t chunks = 0;
    std::size_t samples = 0;
    bool dynamic = false;
    bool cancel = false;
};
voice_experiment::PhonemeParams controls(void* context, std::size_t index, const char* phoneme) {
    auto& state = *static_cast<State*>(context);
    assert(index == state.controls++ && phoneme && *phoneme);
    return {120, state.dynamic && index > 1 ? 0.5f : 1.0f, 0};
}
bool write(void* context, std::span<const std::int16_t> pcm) {
    auto& state = *static_cast<State*>(context);
    assert(!pcm.empty() && pcm.size() <= 160);
    ++state.chunks;
    if (state.cancel) return false;
    state.samples += pcm.size();
    return true;
}
}
int main() {
    using namespace voice_experiment;
    for (auto vocoder : {Vocoder::formant, Vocoder::psola}) {
        State normal;
        auto a = stream_tools(vocoder, "Hello world.", controls, write, &normal);
        assert(a.ok && a.phonemes == normal.controls && a.samples == normal.samples && a.samples > 0);
        State changed; changed.dynamic = true;
        auto b = stream_tools(vocoder, "Hello world.", controls, write, &changed);
        assert(b.ok && b.phonemes == a.phonemes && b.samples > a.samples);
        State stopped; stopped.cancel = true;
        auto c = stream_tools(vocoder, "Hello world.", controls, write, &stopped);
        assert(!c.ok && c.cancelled && stopped.controls == 1 && stopped.chunks == 1);
    }
    State state;
    assert(!stream_tools(Vocoder::phoneme, "Hello", controls, write, &state).ok);
}
