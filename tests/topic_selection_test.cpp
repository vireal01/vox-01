#include "audio/prepared_fifo.hpp"
#include "controls/menu.hpp"
#include "display/menu_screen.hpp"
#include "text/text_generator.hpp"

#include <cassert>
#include <vector>

namespace {

void check_menu()
{
    using enum panel::Event;
    using enum topics::Topic;
    menu::Menu state;
    assert(state.active_topic() == cyberpunk && state.row() == menu::Row::topic);
    auto main_frame = oled::menu_frame(state, 2, false, true);
    assert(!state.handle(encoder_left));
    assert(!state.handle(encoder_clicked) && state.screen() == menu::Screen::main);
    assert(!state.handle(encoder_held) && state.screen() == menu::Screen::main);
    assert(oled::menu_frame(state, 2, false, true) != main_frame);
    assert(!state.handle(encoder_right));
    assert(!state.handle(encoder_right));
    assert(!state.handle(encoder_clicked) && state.screen() == menu::Screen::main);  // Direction.
    assert(!state.handle(encoder_left));

    assert(!state.handle(encoder_clicked) && state.screen() == menu::Screen::topic);
    assert(!state.handle(encoder_left) && state.candidate_topic() == cyberpunk);
    const auto first_page = oled::menu_frame(state, 2, false, true);
    for (std::size_t next = 1; next < topics::kNames.size(); ++next) {
        assert(!state.handle(encoder_right));
        assert(topics::index(state.candidate_topic()) == next);
        assert(state.active_topic() == cyberpunk);
    }
    assert(oled::menu_frame(state, 2, false, true) != first_page);
    assert(!state.handle(encoder_right) && state.candidate_topic() == space);
    assert(!state.handle(encoder_held) && state.screen() == menu::Screen::main && state.active_topic() == cyberpunk);

    assert(!state.handle(encoder_clicked) && state.candidate_topic() == cyberpunk);
    for (std::size_t next = 0; next < 2; ++next) {
        assert(!state.handle(encoder_right));
    }
    assert(state.candidate_topic() == glitch);
    assert(!state.handle(encoder_left) && state.candidate_topic() == ai);
    assert(!state.handle(encoder_right) && state.candidate_topic() == glitch);
    assert(state.handle(encoder_clicked) && state.active_topic() == glitch && state.screen() == menu::Screen::main);
    assert(oled::menu_frame(state, 0, false, true) != oled::menu_frame(state, 1, false, true));
    assert(oled::menu_frame(state, 1, false, true) != oled::menu_frame(state, 2, false, true));
    assert(!state.handle(encoder_clicked) && state.candidate_topic() == glitch);
    assert(!state.handle(encoder_clicked) && state.screen() == menu::Screen::main);  // Confirm unchanged.
}

void check_encoder_hold()
{
    using enum panel::Event;
    panel::Sample sample{{}, true, true};
    panel::Controls controls(sample, 0);
    std::vector<panel::Event> events;
    const auto sample_at = [&](std::uint32_t time, bool pressed) {
        sample.pressed.front() = pressed;
        controls.update(sample, time, [&](panel::Event event) { events.push_back(event); });
    };
    sample_at(1, true);
    sample_at(26, true);
    sample_at(1000, true);
    assert(events.empty());
    sample_at(1001, true);
    sample_at(1600, true);
    sample_at(1700, false);
    sample_at(1725, false);
    assert((events == std::vector{encoder_held}));
    sample_at(1800, true);
    sample_at(1825, true);
    sample_at(1900, false);
    sample_at(1925, false);
    assert((events == std::vector{encoder_held, encoder_clicked}));
}

void check_queue()
{
    using enum topics::Topic;
    phrase_bank::PreparedFifo<int> fifo;
    const text_generator::Phrase text{'A'};
    const auto cyberpunk_request = fifo.selection();
    assert(cyberpunk_request.topic == cyberpunk);
    assert(fifo.offer_text(cyberpunk_request, text));
    assert(fifo.publish(cyberpunk_request, 1));
    assert(fifo.offer_text(cyberpunk_request, text));
    assert(fifo.publish(cyberpunk_request, 2));
    assert(!fifo.publish(cyberpunk_request, 3));
    const auto playing = fifo.take();
    assert(playing == 1 && fifo.size() == 1);
    assert(fifo.offer_text(cyberpunk_request, text));
    assert(fifo.publish(cyberpunk_request, 3));

    std::vector<int> released;
    const auto release = [&](int slot) {
        released.push_back(slot);
        return text;
    };
    assert(!fifo.select(cyberpunk, voice::kDefaultPreset, release) && fifo.size() == 2 && released.empty());
    assert(fifo.select(glitch, voice::kDefaultPreset, release));
    assert((released == std::vector{2, 3}));
    assert(fifo.take() == 0 && !fifo.publish(cyberpunk_request, 4));
    const auto glitch_request = fifo.selection();
    assert(fifo.select(space, voice::kDefaultPreset, release));
    assert(!fifo.publish(glitch_request, 4));
    const auto space_request = fifo.selection();
    assert(fifo.offer_text(space_request, text));
    assert(fifo.publish(space_request, 5) && fifo.size() == 1);
    assert(fifo.offer_text(space_request, text));
    assert(fifo.publish(space_request, 6) && fifo.size() == 2);
    assert(fifo.take() == 5 && fifo.take() == 6);
    assert(fifo.select(cyberpunk, voice::kDefaultPreset, release));
    assert(!fifo.publish(cyberpunk_request, 7));  // Even after returning to Cyberpunk.
    assert((released == std::vector{2, 3}));  // The playing entry stays owned by the app.
}

}  // namespace

int main()
{
    check_menu();
    check_encoder_hold();
    check_queue();
    for (std::size_t index = 0; index < topics::kNames.size(); ++index) {
        const auto topic = static_cast<topics::Topic>(index);
        const auto first = text_generator::fallback_phrase(topic, 0);
        const auto second = text_generator::fallback_phrase(topic, 1);
        assert(first.front() && second.front());
        assert(first.back() == '\0' && second.back() == '\0');
    }
}
