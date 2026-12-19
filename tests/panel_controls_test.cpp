#include "controls/panel_controls.hpp"

#include <cassert>
#include <vector>

int main()
{
    using enum panel::Event;
    panel::Sample sample{{}, true, true};
    panel::Controls controls(sample, 0);
    std::vector<panel::Event> events;
    const auto sample_at = [&](std::uint32_t time) {
        controls.update(sample, time, [&](panel::Event event) { events.push_back(event); });
    };

    for (std::size_t i = 0; i < sample.pressed.size(); ++i) {
        const auto start = static_cast<std::uint32_t>(i * 200);
        sample.pressed[i] = true;
        sample_at(start + 1);
        sample.pressed[i] = false;
        sample_at(start + 5);
        sample.pressed[i] = true;
        sample_at(start + 8);
        sample_at(start + 32);
        assert(events.size() == i);
        sample_at(start + 33);
        sample_at(start + 75);
        assert(events.size() == i + (i != 0));
        sample.pressed[i] = false;
        sample_at(start + 80);
        sample_at(start + 105);
        assert(events.size() == i + 1 + (i == sample.pressed.size() - 1));
    }
    assert((events == std::vector{encoder_clicked, trigger, repeat, voice, voice_released}));
    events.clear();

    std::uint32_t now = 900;
    const auto encoder = [&](bool a, bool b) {
        sample.encoder_a_high = a;
        sample.encoder_b_high = b;
        sample_at(++now);
    };
    encoder(false, true);
    encoder(true, true);
    encoder(false, true);
    encoder(false, false);
    encoder(true, false);
    assert(events.empty());
    encoder(true, true);
    assert((events == std::vector{encoder_right}));

    encoder(true, false);
    encoder(false, false);
    encoder(false, true);
    encoder(true, true);
    assert((events == std::vector{encoder_right, encoder_left}));
    events.clear();

    encoder(false, true);
    encoder(true, false);  // Both bits changed, so discard that partial cycle.
    encoder(true, true);
    assert(events.empty());
    encoder(true, false);  // Reverse the last valid transition.
    encoder(false, false);
    encoder(false, true);
    encoder(true, true);
    encoder(true, false);
    assert((events == std::vector{encoder_left}));
}
