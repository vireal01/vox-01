#include <cassert>

#include "audio/prepared_fifo.hpp"
#include "controls/pot_diagnostics.hpp"

int main()
{
    using namespace voice;
    constexpr std::array boundaries{13, 25, 38, 50, 63, 75, 88};
    static_assert(pot::left_to_right({100, 25, 30})[2] == 100);
    static_assert(formant_preset_zone(0) == 0);
    static_assert(formant_preset_zone(100) == kFormantFxPreset);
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
    assert(formant_preset_at(100, 0) == kFormantFxPreset);
    assert(formant_preset_at(0, 6) == 0);

    static_assert(panel_preset_at(50, 0, 2) == 0);
    static_assert(panel_preset_at(51, 0, 2) == 1);
    static_assert(panel_preset_at(49, 1, 2) == 1);
    static_assert(panel_preset_at(48, 1, 2) == 0);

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
    assert(!select(38));
    assert(fifo.publish(neutral, 1));
    assert(fifo.offer_text(neutral, text));
    assert(select(39));
    assert(recycled == 1 && fifo.size() == 0 && fifo.next_text().text == text);
    assert(!fifo.publish(neutral, 2));
    assert(fifo.selection().formant_preset == 3);
    assert(fifo.publish(fifo.selection(), 3));
    const auto dry = fifo.selection();
    assert(fifo.select(dry.topic, dry.preset, [&](int) { return text; },
                       dry.engine, dry.tools_preset, 0, {}, dry.formant_preset, true));
    assert(fifo.selection().panel_fx);
    assert(!fifo.publish(dry, 4));
}
