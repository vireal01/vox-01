#include "audio/prepared_fifo.hpp"
#include "controls/menu.hpp"
#include "display/menu_screen.hpp"

#include <cassert>

namespace {

using enum voice::PresetId;
using phrase_bank::PreparedPhrase;

void check_presets()
{
    constexpr std::array names{"NORMAL", "DEEP", "SLOW", "GIANT", "NERVOUS", "TINY", "SHARP", "ALIEN"};
    constexpr std::array pitch{100, 60, 90, 50, 130, 170, 150, 190};
    constexpr std::array rate{100, 80, 55, 65, 150, 120, 100, 75};
    static_assert(voice::kPresets.size() == names.size());
    static_assert(voice::kDefaultPreset == normal);
    static_assert(voice::kPicoModel.id == 1 && voice::kPicoModel.name == "PICO");
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto& preset = voice::preset(static_cast<voice::PresetId>(i));
        assert(preset.name == names[i]);
        assert(preset.synthesis.valid());
        assert(preset.synthesis.pitch_percent == pitch[i]);
        assert(preset.synthesis.rate_percent == rate[i]);
        assert(preset.synthesis.gain_percent == 100);
    }
}

bool pixel(const oled::Frame& frame, std::size_t x, std::size_t y)
{
    return (frame[y / 8][x] & (1U << (y % 8))) != 0;
}

void check_menu()
{
    using enum panel::Event;
    using menu::Screen;

    menu::Menu state;
    assert(state.active_preset() == normal);
    assert(!state.handle(encoder_left) && state.row() == menu::Row::voice);
    const auto main = oled::menu_frame(state, 2, false, true);
    assert(!state.handle(encoder_clicked) && state.screen() == Screen::voice);
    const auto voice_frame = oled::menu_frame(state, 2, false, true);
    assert(main != voice_frame);
    assert(!state.handle(encoder_right) && state.screen() == Screen::voice);
    assert(!state.handle(encoder_clicked) && state.screen() == Screen::preset);
    assert(state.candidate_preset() == normal);
    const auto first = oled::menu_frame(state, 2, false, true);
    assert(first != voice_frame);
    assert(!state.handle(encoder_left) && state.candidate_preset() == alien);
    assert(!state.handle(encoder_right) && state.candidate_preset() == normal);
    for (std::size_t i = 1; i < voice::kPresets.size(); ++i) {
        assert(!state.handle(encoder_right));
        assert(voice::index(state.candidate_preset()) == i);
        assert(state.active_preset() == normal);
    }
    assert(!state.handle(encoder_right) && state.candidate_preset() == normal);
    assert(!state.handle(encoder_right) && state.candidate_preset() == deep);
    const auto deep_preview = oled::menu_frame(state, 2, false, true);
    // Both fills use 55 drawable pixels over the same 0–200% range.
    assert(pixel(deep_preview, 78, 34) && !pixel(deep_preview, 79, 34));
    assert(pixel(deep_preview, 84, 44) && !pixel(deep_preview, 85, 44));
    for (std::size_t i = 0; i < voice::kPresets.size(); ++i) {
        assert(pixel(deep_preview, 34 + i * 8, 51));
        assert(pixel(deep_preview, 34 + i * 8, 53) == (i == 1));
    }

    assert(!state.handle(encoder_held) && state.screen() == Screen::voice);
    assert(state.active_preset() == normal);
    assert(!state.handle(encoder_clicked) && state.candidate_preset() == normal);
    assert(!state.handle(encoder_clicked) && state.screen() == Screen::voice);
    assert(!state.handle(encoder_clicked));
    assert(!state.handle(encoder_right) && state.candidate_preset() == deep);
    assert(state.handle(encoder_clicked) && state.screen() == Screen::voice);
    assert(state.active_preset() == deep);
    assert(oled::menu_frame(state, 2, false, true) != voice_frame);
    assert(!state.handle(encoder_clicked) && state.candidate_preset() == deep);
    assert(oled::menu_frame(state, 2, false, true) != deep_preview);
    assert(!state.handle(encoder_held) && state.screen() == Screen::voice);
    assert(!state.handle(encoder_held) && state.screen() == Screen::main);
    assert(oled::menu_frame(state, 2, false, true) != main);
}

void check_preparation()
{
    using enum topics::Topic;
    const tinystories::Phrase first{'O', 'n', 'e'};
    const tinystories::Phrase second{'T', 'w', 'o'};
    const tinystories::Phrase third{'T', 'h', 'r', 'e', 'e'};
    const std::int16_t old_pcm[]{1, 2, 3};
    const std::int16_t new_pcm[]{4, 5};
    phrase_bank::PreparedFifo<PreparedPhrase*> fifo;
    const auto original = fifo.selection();
    PreparedPhrase a{first, {old_pcm, 16000}, 1, original};
    PreparedPhrase b{second, {old_pcm, 16000}, 2, original};
    const auto invalidate = [](PreparedPhrase* entry) {
        entry->audio = {};
        return entry->text;
    };

    assert(fifo.offer_text(original, first));
    assert(fifo.publish(original, &a));
    assert(fifo.offer_text(original, second));
    assert(fifo.publish(original, &b));
    assert(!fifo.select(water, normal, invalidate));
    assert(fifo.size() == 2 && !b.audio.samples.empty());
    const auto* playing = fifo.take();
    assert(playing == &a && playing->matches(fifo.selection()));
    assert(fifo.offer_text(original, third, first));  // A render is in flight.
    assert(fifo.select(water, deep, invalidate));
    const auto deep_request = fifo.selection();
    assert(fifo.size() == 0 && b.audio.samples.empty());
    assert(fifo.next_text().text == second);
    assert(!fifo.offer_text(deep_request, first));
    assert(!fifo.publish(original, &b));  // Old render cannot enter the new queue.
    assert(!playing->matches(fifo.selection()));  // Repeat is immediately ineligible.
    assert(playing->audio.samples.data() == old_pcm && playing->audio.samples.size() == 3);

    b = {second, {new_pcm, 16000}, 3, deep_request};
    assert(fifo.publish(deep_request, &b));
    assert(fifo.next_text().text == third && !fifo.next_text().fallback.front());
    assert(fifo.select(water, slow, invalidate));
    const auto slow_request = fifo.selection();
    assert(fifo.size() == 0 && fifo.next_text().text == second);
    assert(fifo.select(water, deep, invalidate));  // Returning to the same preset changes revision.
    assert(!fifo.publish(deep_request, &b) && !fifo.publish(slow_request, &b));

    const auto latest = fifo.selection();
    b = {second, {new_pcm, 16000}, 4, latest};
    PreparedPhrase c{third, {new_pcm, 16000}, 5, latest};
    assert(fifo.publish(latest, &b));
    assert(fifo.publish(latest, &c));
    assert(fifo.size() == 2 && fifo.take() == &b && fifo.take() == &c);
    assert(b.matches(latest));
    assert(!playing->matches(latest));  // Completing old playback does not update its revision.

    // Generated text survives a preset-only change, including generation that was
    // running at the moment of confirmation. Topic changes abandon it.
    assert(fifo.select(water, tiny, invalidate));
    assert(fifo.offer_text(latest, first, second));
    assert(fifo.next_text().text == first && !fifo.next_text().fallback.front());
    assert(fifo.select(air, tiny, invalidate));
    const auto air_request = fifo.selection();
    assert(!fifo.next_text().text.front() && !fifo.offer_text(latest, first));
    assert(fifo.offer_text(air_request, second));
    assert(fifo.select(air, alien, invalidate));
    assert(fifo.select(water, alien, invalidate));
    assert(!fifo.offer_text(latest, first) && !fifo.offer_text(air_request, first));
    assert(!fifo.publish(air_request, &c));
    const auto water_again = fifo.selection();
    assert(fifo.offer_text(water_again, third));
    c = {third, {new_pcm, 16000}, 6, water_again};
    assert(fifo.publish(water_again, &c) && fifo.size() == 1);
    assert(fifo.offer_text(water_again, first));
    b = {first, {new_pcm, 16000}, 7, water_again};
    assert(fifo.publish(water_again, &b) && fifo.size() == 2);
}

}  // namespace

int main()
{
    check_presets();
    check_menu();
    check_preparation();
}
