#include "controls/menu.hpp"
#include "audio/prepared_fifo.hpp"
#include "display/menu_screen.hpp"
#include <cassert>
int main() {
    menu::Menu m;
    using E = panel::Event;
    assert(m.active_engine() == voice::Engine::pico);
    m.handle(E::encoder_left); m.handle(E::encoder_clicked);
    assert(m.screen() == menu::Screen::voice);
    m.handle(E::encoder_left); m.handle(E::encoder_clicked);
    assert(m.screen() == menu::Screen::model);
    m.handle(E::encoder_right);
    assert(m.candidate_engine() == voice::Engine::cmu && m.active_engine() == voice::Engine::pico);
    m.handle(E::encoder_held);
    assert(m.active_engine() == voice::Engine::pico);
    m.handle(E::encoder_clicked); m.handle(E::encoder_right);
    assert(m.handle(E::encoder_clicked));
    assert(m.active_engine() == voice::Engine::cmu);
    m.handle(E::encoder_right); m.handle(E::encoder_clicked);
    assert(m.screen() == menu::Screen::voice); // No unsupported preset controls.
    m.handle(E::encoder_held);
    const auto cmu_frame = oled::menu_frame(m, 2, false, true);
    menu::Menu original;
    original.handle(E::encoder_left); // Same main-menu row, Pico selected.
    assert(cmu_frame != oled::menu_frame(original, 2, false, true));
    phrase_bank::PreparedFifo<int> fifo;
    auto old = fifo.selection();
    const tinystories::Phrase phrase{'H','i'};
    assert(fifo.offer_text(old, phrase));
    assert(fifo.publish(old, 42));
    assert(fifo.select(topics::Topic::water, voice::kDefaultPreset,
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
