#include <cassert>
#include "audio/clock.hpp"
#include "audio/prepared_fifo.hpp"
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
    musical_clock::ExternalClock external(2, 2'000'000);
    assert(external.trains() == 0 && external.bpm() == 0);
    assert(external.pulse(1000));
    assert(!external.pulse(251'000));
    assert(external.pulse(501'000));
    assert(external.trains() == 1 && external.bpm() == 120);
    for (unsigned i = 3; i <= 80; ++i) {
        assert(external.pulse(1000 + i * 250'000) == (i % 2 == 0));
        assert(external.trains() == 1);
    }
    assert(external.pulse(22'001'000));
    assert(external.trains() == 2);
    assert(!external.pulse(22'301'000));
    assert(external.pulse(22'601'000));
    assert(external.bpm() == 100);
    assert(!external.pulse(22'851'000));
    assert(external.pulse(23'101'000));
    assert(external.bpm() == 100);
    assert(!external.pulse(23'351'000));
    assert(external.pulse(23'601'000));
    assert(external.bpm() == 120);

    menu::Menu menu;
    using E = panel::Event;
    menu.handle(E::encoder_right); menu.handle(E::encoder_right); menu.handle(E::encoder_clicked);
    assert(menu.screen() == menu::Screen::clock);
    menu.handle(E::encoder_clicked); menu.handle(E::encoder_right);
    assert(menu.bpm() == 121);
    menu.handle(E::encoder_clicked); menu.handle(E::encoder_left); menu.handle(E::encoder_clicked);
    menu.handle(E::encoder_right);
    assert(!menu.external() && menu.candidate_source() == musical_clock::Source::external);
    menu.handle(E::encoder_clicked);
    assert(menu.external());
    for (int i = 0; i < 6; ++i) menu.handle(E::encoder_right);
    menu.handle(E::encoder_clicked); menu.handle(E::encoder_clicked);
    assert(menu.metronome_enabled());
    menu.handle(E::encoder_right); menu.handle(E::encoder_clicked); menu.handle(E::encoder_right);
    assert(menu.volume() == 55);

    menu::Menu rhythm_menu;
    rhythm_menu.handle(E::encoder_right);
    rhythm_menu.handle(E::encoder_right);
    rhythm_menu.handle(E::encoder_clicked);
    rhythm_menu.handle(E::encoder_right);
    rhythm_menu.handle(E::encoder_clicked);
    assert(!rhythm_menu.sync_beat() && !rhythm_menu.rhythm_config());
    rhythm_menu.handle(E::encoder_right);
    assert(rhythm_menu.sync_beat() && !rhythm_menu.rhythm_config());
    rhythm_menu.handle(E::encoder_right);
    assert(rhythm_menu.sync_beat() && rhythm_menu.rhythm_config());
    constexpr std::uint32_t opened = UINT32_MAX - 100;
    rhythm_menu.open_external_prompt(opened);
    assert(rhythm_menu.external_prompt() && rhythm_menu.external_yes());
    rhythm_menu.handle(E::encoder_held);
    rhythm_menu.expire_external_prompt(opened + 14'999U);
    assert(rhythm_menu.external_prompt() && !rhythm_menu.external());
    rhythm_menu.expire_external_prompt(opened + 15'000U);
    assert(!rhythm_menu.external_prompt() && !rhythm_menu.external());
    assert(rhythm_menu.screen() == menu::Screen::sync);
    rhythm_menu.open_external_prompt(20'000);
    rhythm_menu.handle(E::encoder_right);
    assert(!rhythm_menu.external_yes());
    rhythm_menu.handle(E::encoder_clicked);
    assert(!rhythm_menu.external_prompt() && !rhythm_menu.external());
    const auto initial_config = *rhythm_menu.rhythm_config();
    assert(initial_config.bpm == 120 && initial_config.beats == 4 && initial_config.grid_ticks == 2);
    rhythm_menu.handle(E::encoder_clicked);
    rhythm_menu.handle(E::encoder_right);
    rhythm_menu.handle(E::encoder_clicked);
    rhythm_menu.handle(E::encoder_right);
    assert(rhythm_menu.rhythm_config()->beats == 8);

    rhythm_menu.set_external_bpm(96);
    rhythm_menu.open_external_prompt(30'000);
    assert(rhythm_menu.external_yes() && rhythm_menu.rhythm_config()->bpm == 120);
    rhythm_menu.handle(E::encoder_clicked);
    assert(!rhythm_menu.external_prompt() && rhythm_menu.external());
    assert(rhythm_menu.rhythm_config()->bpm == 96 && rhythm_menu.bpm() == 120);

    phrase_bank::PreparedFifo<int> fifo;
    const auto unplanned = fifo.selection();
    const decltype(fifo.next_text().text) phrase{'H', 'i'};
    const auto recycle = [&](int slot) {
        assert(slot == 1);
        return phrase;
    };
    assert(fifo.offer_text(unplanned, phrase));
    assert(fifo.publish(unplanned, 1));
    assert(fifo.select(unplanned.topic, unplanned.preset, recycle, unplanned.engine,
                       unplanned.tools_preset, 0, initial_config));
    assert(fifo.size() == 0 && fifo.next_text().text == phrase);
    const auto planned = fifo.selection();
    assert(!fifo.publish(unplanned, 2));
    auto faster = initial_config;
    ++faster.bpm;
    assert(fifo.select(planned.topic, planned.preset, recycle, planned.engine,
                       planned.tools_preset, 0, faster));
    assert(!fifo.publish(planned, 2));
    assert(fifo.publish(fifo.selection(), 3));
}
