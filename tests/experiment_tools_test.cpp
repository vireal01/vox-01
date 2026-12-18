#include "audio/experiment_tools.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

int main() {
    using namespace voice_experiment;
    std::vector<std::int16_t> pcm(160'000);
    const auto direct = render_tools(Vocoder::phoneme, "Hello world.", 0, 1, pcm);
    assert(direct.ok && direct.samples > 1000);
    assert(!render_tools(Vocoder::phoneme, "Hello world.", 180, 1, pcm).ok);
    for (const auto engine : {Vocoder::formant, Vocoder::psola}) {
        VisemeTimeline timeline;
        const auto timed = render_tools(engine, "The future remembers nothing.", 120, 1, pcm, {}, &timeline);
        assert(timed.ok && timeline.size > 1);
        assert(timeline.sample_offsets[0] == 0);
        assert(timeline.sample_offsets[timeline.size - 1] <= timed.samples);
        for (std::size_t i = 1; i < timeline.size; ++i)
            assert(timeline.sample_offsets[i - 1] <= timeline.sample_offsets[i]);
        const auto normal = render_tools(engine, "The future remembers nothing.", 120, 1, pcm);
        assert(normal.ok && normal.samples > 1600 && normal.samples < pcm.size());
        assert(std::any_of(pcm.begin(), pcm.begin() + normal.samples, [](auto s) { return s != 0; }));
        const auto slow = render_tools(engine, "The future remembers nothing.", 120, 0.5f, pcm);
        assert(slow.ok && slow.samples > normal.samples);
        assert(!render_tools(engine, "", 120, 1, pcm).ok);
        assert(!render_tools(engine, "hello", 120, 0, pcm).ok);
        std::int16_t small[2]{};
        assert(!render_tools(engine, "hello", 120, 1, small).ok);
    }
}
