#include <cassert>

#include "audio/prepared_fifo.hpp"
#include "controls/pot_diagnostics.hpp"

int main()
{
    using namespace voice;
    constexpr std::array boundaries{15, 29, 43, 58, 72, 86};
    static_assert(pot::left_to_right({100, 25, 30})[2] == 100);
    static_assert(formant_preset_zone(0) == 0);
    static_assert(formant_preset_zone(100) == kFormantPresets.size() - 1);
    static_assert(kFormantPresets[kDefaultFormantPreset].name == "Neutral");
    for (std::size_t i = 0; i < boundaries.size(); ++i) {
        const int boundary = boundaries[i];
        assert(formant_preset_at(boundary - 1, {}) == i);
        assert(formant_preset_at(boundary, {}) == i + 1);
        assert(formant_preset_at(boundary, i) == i);
        assert(formant_preset_at(boundary + 1, i) == i + 1);
        assert(formant_preset_at(boundary - 1, i + 1) == i + 1);
        assert(formant_preset_at(boundary - 2, i + 1) == i);
    }
    assert(formant_preset_at(100, 0) == 6);
    assert(formant_preset_at(0, 6) == 0);

    using phrase_bank::PreparedFifo;
    PreparedFifo<int> fifo;
    const text_generator::Phrase text{"Hello."};
    unsigned recycled = 0;
    const auto select = [&](int percent) {
        return fifo.select(topics::Topic::cyberpunk, kDefaultPreset,
            [&](int) { ++recycled; return text; },
            Engine::tinyttstools, ToolsPreset::formant, 0, {},
            formant_preset_at(percent, fifo.selection().formant_preset));
    };
    assert(select(35));  // Switch from the FIFO default, Pico, to Formant.
    assert(!select(35));
    const auto neutral = fifo.selection();
    assert(fifo.offer_text(neutral, text));
    assert(!select(43));
    assert(fifo.publish(neutral, 1));
    assert(fifo.offer_text(neutral, text));
    assert(select(44));
    assert(recycled == 1 && fifo.size() == 0 && fifo.next_text().text == text);
    assert(!fifo.publish(neutral, 2));
    assert(fifo.selection().formant_preset == 3);
    assert(fifo.publish(fifo.selection(), 3));
}
