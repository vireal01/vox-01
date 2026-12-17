#include <cassert>
#include <cstdint>
#include "audio/quantized_trigger.hpp"
#include "controls/menu.hpp"
int main() {
    playback::QuantizedTrigger pending;
    assert(!pending.request(false, 10, false, false));
    assert(!pending.request(false, 10, true, true));
    assert(pending.request(false, 10, true, false));
    assert(!pending.ready(10));
    assert(!pending.request(true, 10, true, false));
    assert(pending.ready(11));
    assert(!pending.repeat());
    pending.cancel();
    assert(!pending.ready(11));
    assert(pending.request(true, UINT32_MAX, true, false));
    assert(pending.repeat() && pending.ready(0));
    pending.cancel();
    assert(!pending.pending());
    assert(pending.request(false, 20, true, false));
    assert(pending.missed(22) && !pending.ready(22));
    pending.cancel();

    menu::Menu menu;
    using E = panel::Event;
    menu.handle(E::encoder_right); menu.handle(E::encoder_right); menu.handle(E::encoder_clicked);
    menu.handle(E::encoder_right); menu.handle(E::encoder_clicked);
    assert(menu.screen() == menu::Screen::sync && !menu.sync_beat());
    menu.handle(E::encoder_right); assert(menu.sync_beat());
    menu.handle(E::encoder_clicked); assert(menu.screen() == menu::Screen::clock);
}
