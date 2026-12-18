#include "controls/menu.hpp"
#include "audio/prepared_fifo.hpp"
#include "display/menu_screen.hpp"
#include <cassert>
int main() {
    menu::Menu m;
    using E = panel::Event;
    assert(m.active_engine() == voice::Engine::pico);
    m.handle(E::encoder_left); m.handle(E::encoder_clicked);
    assert(m.screen() == menu::Screen::main);
    for (int i = 0; i < 3; ++i) {
        m.cycle_voice();
        assert(m.active_engine() != voice::Engine::cmu);
    }
    assert(m.active_engine() == voice::Engine::pico);
    phrase_bank::PreparedFifo<int> fifo;
    auto old = fifo.selection();
    const text_generator::Phrase phrase{'H','i'};
    assert(fifo.offer_text(old, phrase));
    assert(fifo.publish(old, 42));
    assert(fifo.select(topics::Topic::cyberpunk, voice::kDefaultPreset,
                       [&](int) { return phrase; }, voice::Engine::cmu));
    assert(fifo.size() == 0 && fifo.next_text().text == phrase);
    assert(fifo.selection().engine == voice::Engine::cmu);
    assert(!fifo.publish(old, 43));
    const auto cmu = fifo.selection();
    assert(!fifo.discard_text(old));
    assert(fifo.discard_text(cmu));
    assert(!fifo.next_text().text.front());
    assert(fifo.offer_text(cmu, phrase));
    assert(fifo.publish(cmu, 44));
}
