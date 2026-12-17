#include <cassert>
#include "audio/clock.hpp"
#include "controls/menu.hpp"
int main() {
    for (int bpm : {40, 120, 137, 240}) {
        musical_clock::Clock clock;
        int beats = 0;
        for (int i = 0; i < 16000 * 60; ++i) beats += clock.advance(bpm);
        assert(beats == bpm);
    }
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
