#include "menu_screen.hpp"

namespace {

void right(oled::Frame& frame, std::size_t y, std::string_view text)
{
    oled::draw_text(frame, 123 - oled::text_width(text), y, text);
}

}  // namespace

oled::Frame oled::menu_frame(const menu::TopicMenu& state, std::size_t ready, bool playing,
                            bool bank_ok)
{
    Frame frame{};
    invert_rect(frame, 4, 12, 120, 1);

    if (state.editing()) {
        const auto cursor = topics::index(state.candidate());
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
    const std::array<std::string_view, 3> values{"01", topics::name(state.active()), "MEMORY"};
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
    draw_text(frame, (kWidth - text_width(status)) / 2, 55, status);
    return frame;
}
