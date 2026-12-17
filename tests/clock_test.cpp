#include <cassert>
#include "audio/clock.hpp"
#include "controls/menu.hpp"
int main() {
    for (unsigned bpm : {40, 120, 137, 240}) {
        musical_clock::Clock clock(0);
        std::uint64_t beats = 0;
        for (std::uint64_t us = 1000; us <= 60'000'000; us += 1000)
            beats += clock.advance(us, bpm);
        assert(beats == bpm);
    }
    musical_clock::Clock delayed(0);
    assert(delayed.advance(250'000, 120) == 0);
    assert(delayed.advance(2'000'000, 120) == 4);
    assert(delayed.last_beat_us(120) == 2'000'000);
    musical_clock::Clock changed(0);
    assert(changed.advance(250'000, 120) == 0);
    assert(changed.advance(750'000, 60) == 1);
    assert(changed.last_beat_us(60) == 750'000);
    assert(changed.advance(700'000, 60) == 0);
    menu::Menu menu;
    using E = panel::Event;
    menu.handle(E::encoder_right); menu.handle(E::encoder_right); menu.handle(E::encoder_clicked);
    assert(menu.screen() == menu::Screen::clock);
    menu.handle(E::encoder_clicked); menu.handle(E::encoder_right);
    assert(menu.bpm() == 121);
    menu.handle(E::encoder_clicked); menu.handle(E::encoder_left); menu.handle(E::encoder_clicked);
    menu.handle(E::encoder_right); assert(menu.external()); menu.handle(E::encoder_clicked);
    for (int i = 0; i < 4; ++i) menu.handle(E::encoder_right);
    menu.handle(E::encoder_clicked); menu.handle(E::encoder_clicked);
    assert(menu.metronome_enabled());
    menu.handle(E::encoder_right); menu.handle(E::encoder_clicked); menu.handle(E::encoder_right);
    assert(menu.volume() == 55);
}
