#include "menu_screen.hpp"

#include <cstdio>

namespace {

void right(oled::Frame& frame, std::size_t y, std::string_view text)
{
    oled::draw_text(frame, 123 - oled::text_width(text), y, text);
}

void centered(oled::Frame& frame, std::size_t y, std::string_view text)
{
    oled::draw_text(frame, (oled::kWidth - oled::text_width(text)) / 2, y, text);
}

void parameter(oled::Frame& frame, std::size_t y, std::string_view label, int percent)
{
    char value[8];
    std::snprintf(value, sizeof(value), "%d%%", percent);
    oled::draw_text(frame, 7, y, label);
    oled::draw_text(frame, 56 - oled::text_width(value), y, value);

    constexpr std::size_t kBarX = 61;
    constexpr std::size_t kBarWidth = 59;
    constexpr std::size_t kPercentScale = 200;
    oled::invert_rect(frame, kBarX, y, kBarWidth, 7);
    oled::invert_rect(frame, kBarX + 1, y + 1, kBarWidth - 2, 5);
    oled::invert_rect(frame, kBarX + 2, y + 2,
                      (kBarWidth - 4) * percent / kPercentScale, 3);
}

void draw_preset(oled::Frame& frame, const menu::Menu& state)
{
    const auto cursor = voice::index(state.candidate_preset());
    const auto& preset = voice::preset(state.candidate_preset());
    char position[16];
    std::snprintf(position, sizeof(position), "%u/%u", static_cast<unsigned>(cursor + 1),
                  static_cast<unsigned>(voice::kPresets.size()));
    oled::draw_text(frame, 5, 2, "PRESET");
    right(frame, 2, position);

    oled::draw_text(frame, 7, 19, "<");
    right(frame, 19, ">");
    const auto width = 2 * oled::text_width(preset.name);
    oled::draw_text(frame, (oled::kWidth - width) / 2, 15, preset.name, 2);
    parameter(frame, 31, "PITCH", preset.synthesis.pitch_percent);
    parameter(frame, 41, "RATE", preset.synthesis.rate_percent);

    constexpr std::size_t kStep = 8;
    constexpr std::size_t kStart = (oled::kWidth - kStep * voice::kPresets.size()) / 2 + 2;
    for (std::size_t i = 0; i < voice::kPresets.size(); ++i) {
        oled::invert_rect(frame, kStart + i * kStep, 51, 4, i == cursor ? 3 : 1);
    }
    centered(frame, 57, state.active_preset() == state.candidate_preset()
                        ? "ACTIVE PRESET" : "PRESS TO SELECT");
}

void draw_voice(oled::Frame& frame, const menu::Menu& state)
{
    oled::draw_text(frame, 5, 2, "VOICE");
    oled::draw_text(frame, 6, 18, "VOICE");
    char model[18];
    const auto& voice_model = voice::kPicoModel;
    std::snprintf(model, sizeof(model), "%02u / %.*s", voice_model.id,
                  static_cast<int>(voice_model.name.size()), voice_model.name.data());
    right(frame, 18, model);

    oled::draw_text(frame, 6, 30, "PRESET");
    const auto name = voice::preset(state.active_preset()).name;
    oled::draw_text(frame, 111 - oled::text_width(name), 30, name);
    right(frame, 30, ">");
    oled::invert_rect(frame, 4, 29, 120, 9);
    oled::invert_rect(frame, 4, 50, 120, 1);
    centered(frame, 55, "HOLD TO GO BACK");
}

}  // namespace

oled::Frame oled::menu_frame(const menu::Menu& state, std::size_t ready, bool playing,
                            bool bank_ok)
{
    Frame frame{};
    invert_rect(frame, 4, 12, 120, 1);

    if (state.screen() == menu::Screen::preset) {
        draw_preset(frame, state);
        return frame;
    }
    if (state.screen() == menu::Screen::voice) {
        draw_voice(frame, state);
        return frame;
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
    if (playing || ready > 0) {
        right(frame, 2, playing ? "PLAYING" : "READY");
    }
    constexpr std::array<std::string_view, 3> labels{"VOICE", "TOPIC", "DIRECTION"};
    const std::array<std::string_view, 3> values{voice::preset(state.active_preset()).name,
                                                 topics::name(state.active_topic()), "MEMORY"};
    for (std::size_t row = 0; row < labels.size(); ++row) {
        const auto y = 17 + 11 * row;
        draw_text(frame, 6, y, labels[row]);
        right(frame, y, values[row]);
        if (row == static_cast<std::size_t>(state.row())) {
            invert_rect(frame, 4, y - 1, 120, 9);
        }
    }

    invert_rect(frame, 4, 50, 120, 1);
    constexpr std::array<std::string_view, 3> statuses{
        "GENERATING", "1 PHRASE READY", "2 PHRASES READY",
    };
    const auto status = bank_ok ? statuses[ready] : std::string_view{"BANK ERROR"};
    centered(frame, 55, status);
    return frame;
}
