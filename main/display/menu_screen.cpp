#include "menu_screen.hpp"

#include "engine_artwork.hpp"
#include "viseme_artwork.hpp"

#include <algorithm>
#include <cstdio>

namespace oled {
Frame pots_frame(const std::array<std::string_view, 3>& labels,
                 const std::array<std::string_view, 3>& values)
{
    Frame frame{};
    draw_text(frame, 5, 2, "CONTROLS");
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const auto y = 18 + i * 15;
        draw_text(frame, 8, y, labels[i]);
        oled::draw_text(frame, 123 - oled::text_width(values[i]), y, values[i]);
    }
    return frame;
}
}  // namespace oled

namespace {

template <std::size_t N>
oled::Frame unpack(const std::array<std::uint8_t, N>& bytes)
{
    oled::Frame frame{};
    static_assert(N == oled::kWidth * oled::kPages);
    for (std::size_t p = 0; p < oled::kPages; ++p)
        std::copy_n(bytes.begin() + p * oled::kWidth, oled::kWidth, frame[p].begin());
    return frame;
}

void right(oled::Frame& frame, std::size_t y, std::string_view text)
{
    oled::draw_text(frame, 123 - oled::text_width(text), y, text);
}

void centered(oled::Frame& frame, std::size_t y, std::string_view text)
{
    oled::draw_text(frame, (oled::kWidth - oled::text_width(text)) / 2, y, text);
}


}  // namespace

oled::Frame oled::menu_frame(const menu::Menu& state, std::size_t ready, bool playing,
                            bool bank_ok, unsigned beat, bool pending)
{
    Frame frame{};
    invert_rect(frame, 4, 12, 120, 1);

    if (state.screen() == menu::Screen::clock) {
        draw_text(frame, 5, 2, "CLOCK");
        if (beat % 2) invert_rect(frame, 118, 2, 5, 5);
        constexpr std::array<std::string_view, 5> labels{"SOURCE", "BPM", "SYNC", "LENGTH*", "METRONOME"};
        char bpm[8]; std::snprintf(bpm, sizeof(bpm), "%d", state.bpm());
        const std::array<std::string_view, 5> values{state.external() ? "EXT*" : "INT", bpm, state.sync_beat() ? "BEAT" : "FREE", "4 BEATS", state.metronome_enabled() ? "ON" : "OFF"};
        const auto cursor = static_cast<std::size_t>(state.clock_row());
        const std::size_t first = cursor >= 4 ? 1 : 0;
        for (std::size_t i = 0; i < 4; ++i) {
            const auto row = first + i, y = 16 + 9 * i;
            draw_text(frame, 6, y, labels[row]); right(frame, y, values[row]);
            if (row == cursor) invert_rect(frame, 4, y - 1, 120, 9);
        }
        invert_rect(frame, 4, 53, 120, 1); centered(frame, 56, "HOLD TO GO BACK");
        return frame;
    }
    if (state.screen() == menu::Screen::sync) {
        draw_text(frame, 5, 2, "SYNC");
        centered(frame, 28, state.sync_beat() ? "BEAT" : "FREE");
        centered(frame, 56, "PRESS TO CONFIRM"); return frame;
    }
    if (state.screen() == menu::Screen::bpm || state.screen() == menu::Screen::source || state.screen() == menu::Screen::volume) {
        const bool bpm_screen = state.screen() == menu::Screen::bpm;
        const bool source_screen = state.screen() == menu::Screen::source;
        draw_text(frame, 5, 2, bpm_screen ? "BPM" : source_screen ? "SOURCE" : "VOLUME");
        char value[16];
        if (source_screen) std::snprintf(value, sizeof(value), "%s", state.external() ? "EXTERNAL*" : "INTERNAL");
        else std::snprintf(value, sizeof(value), bpm_screen ? "%d" : "%d%%", bpm_screen ? state.bpm() : state.volume());
        centered(frame, 28, value); centered(frame, 56, "PRESS TO CONFIRM"); return frame;
    }
    if (state.screen() == menu::Screen::metronome) {
        draw_text(frame, 5, 2, "METRONOME");
        draw_text(frame, 6, 20, "ENABLED"); right(frame, 20, state.metronome_enabled() ? "ON" : "OFF");
        char volume[8]; std::snprintf(volume, sizeof(volume), "%d%%", state.volume());
        draw_text(frame, 6, 32, "VOLUME"); right(frame, 32, volume);
        invert_rect(frame, 4, state.metronome_row() == menu::MetronomeRow::enabled ? 19 : 31, 120, 9);
        invert_rect(frame, 4, 50, 120, 1); centered(frame, 55, "HOLD TO GO BACK"); return frame;
    }
    if (state.screen() == menu::Screen::topic) {
        const auto cursor = topics::index(state.candidate_topic());
        const auto page = cursor / topics::kPerPage;
        draw_text(frame, 5, 2, "TOPIC");
        right(frame, 2, page == 0 ? "1/2" : "2/2");
        for (std::size_t cell = 0; cell < topics::kPerPage; ++cell) {
            const auto x = cell % 2 == 0 ? 4 : 67;
            const auto y = 16 + 10 * (cell / 2);
            draw_text(frame, x + 3, y, topics::kNames[page * topics::kPerPage + cell]);
            if (cell == cursor % topics::kPerPage) {
                invert_rect(frame, x, y - 1, 57, 9);
            }
        }
        for (std::size_t indicator = 0; indicator < 2; ++indicator) {
            invert_rect(frame, 55 + 11 * indicator, 59, 7, indicator == page ? 2 : 1);
        }
        return frame;
    }

    draw_text(frame, 5, 2, "VOX-01");
    if (pending || playing || ready > 0) {
        right(frame, 2, pending ? "PENDING" : playing ? "PLAYING" : "READY");
    }
    constexpr std::array<std::string_view, 4> labels{"VOICE", "TOPIC", "DIRECTION", "CLOCK"};
    char clock_value[16]; std::snprintf(clock_value, sizeof(clock_value), "%d %s", state.bpm(), state.external() ? "EXT*" : "INT");
    const std::array<std::string_view, 4> values{
        voice::selected_name(state.active_engine(), state.active_tools_preset()),
        topics::name(state.active_topic()), "MEMORY", clock_value};
    for (std::size_t row = 0; row < labels.size(); ++row) {
        const auto y = 15 + 9 * row;
        draw_text(frame, 6, y, labels[row]);
        right(frame, y, values[row]);
        if (row == static_cast<std::size_t>(state.row())) {
            invert_rect(frame, 4, y - 1, 120, 9);
        }
    }

    invert_rect(frame, 4, 52, 120, 1);
    constexpr std::array<std::string_view, 3> statuses{
        "GENERATING", "1 PHRASE READY", "2 PHRASES READY",
    };
    const auto status = bank_ok ? statuses[ready] : std::string_view{"BANK ERROR"};
    centered(frame, 55, status);
    return frame;
}

oled::Frame oled::character_frame(voice::Engine engine, voice::ToolsPreset tools_preset,
                                  bool speaking)
{
    if (speaking) {
        if (engine == voice::Engine::tinyttstools && tools_preset == voice::ToolsPreset::formant) return unpack(viseme_art::formant_base);
        if (engine == voice::Engine::tinyttstools) return unpack(viseme_art::psola_base);
        return unpack(viseme_art::pico_base);
    }
    if (engine == voice::Engine::tinyttstools && tools_preset == voice::ToolsPreset::formant) {
        return kFormantThinking;
    }
    if (engine == voice::Engine::tinyttstools) {
        return kPsolaThinking;
    }
    return kPicoThinking;
}

std::array<std::size_t, 4> oled::mouth_rect(voice::Engine engine, voice::ToolsPreset tools_preset)
{
    if (engine == voice::Engine::tinyttstools && tools_preset == voice::ToolsPreset::formant) return {34,58,4,4};
    if (engine == voice::Engine::tinyttstools) return {50,27,4,4};
    return {52,24,4,3};
}

void oled::apply_character_viseme(Frame& frame, voice::Engine engine, voice::ToolsPreset tools_preset,
                                  voice_experiment::Viseme mouth)
{
    const auto rect = mouth_rect(engine, tools_preset);
    const auto put = [&](const auto& data) {
        for (std::size_t p=0; p<rect[3]; ++p)
            for (std::size_t x=0; x<rect[1]; ++x)
                frame[rect[2]+p][rect[0]+x] = data[p*rect[1]+x];
    };
    if (engine == voice::Engine::tinyttstools && tools_preset == voice::ToolsPreset::formant) {
        switch(mouth) { case voice_experiment::Viseme::wide_open: put(viseme_art::formant_wide_open); break; case voice_experiment::Viseme::spread: put(viseme_art::formant_spread); break; case voice_experiment::Viseme::rounded: put(viseme_art::formant_rounded); break; case voice_experiment::Viseme::teeth: put(viseme_art::formant_teeth); break; default: break; }
    } else if (engine == voice::Engine::tinyttstools) {
        switch(mouth) { case voice_experiment::Viseme::wide_open: put(viseme_art::psola_wide_open); break; case voice_experiment::Viseme::spread: put(viseme_art::psola_spread); break; case voice_experiment::Viseme::rounded: put(viseme_art::psola_rounded); break; case voice_experiment::Viseme::teeth: put(viseme_art::psola_teeth); break; default: break; }
    } else {
        switch(mouth) { case voice_experiment::Viseme::wide_open: put(viseme_art::pico_wide_open); break; case voice_experiment::Viseme::spread: put(viseme_art::pico_spread); break; case voice_experiment::Viseme::rounded: put(viseme_art::pico_rounded); break; case voice_experiment::Viseme::teeth: put(viseme_art::pico_teeth); break; default: break; }
    }
}
