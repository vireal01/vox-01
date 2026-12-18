#include "display/menu_screen.hpp"

#include <cassert>

int main()
{
    using voice::Engine;
    using voice::ToolsPreset;
    using voice_experiment::Viseme;
    constexpr std::array poses{Viseme::closed, Viseme::wide_open, Viseme::spread,
                               Viseme::rounded, Viseme::teeth};
    struct Character {
        Engine engine;
        ToolsPreset preset;
        std::array<std::size_t, 4> rect;
    };
    constexpr std::array characters{
        Character{Engine::pico, ToolsPreset::formant, {52, 24, 4, 3}},
        Character{Engine::tinyttstools, ToolsPreset::formant, {34, 58, 4, 4}},
        Character{Engine::tinyttstools, ToolsPreset::psola, {50, 27, 4, 4}},
    };

    for (const auto& [engine, preset, rect] : characters) {
        const auto base = oled::character_frame(engine, preset, true);
        const auto thinking = oled::character_frame(engine, preset, false);
        assert(oled::mouth_rect(engine, preset) == rect);
        assert(thinking == base);

        const auto [x, width, first_page, page_count] = rect;
        std::array<oled::Frame, poses.size()> expected{};
        for (std::size_t next = 0; next < poses.size(); ++next) {
            expected[next] = base;
            if (poses[next] != Viseme::closed) {
                oled::apply_character_viseme(expected[next], engine, preset, poses[next]);
            }
            if (engine == Engine::pico) {
                for (std::size_t earlier = 0; earlier < next; ++earlier) {
                    assert(expected[next] != expected[earlier]);
                }
            }
        }

        for (const auto prev : poses) {
            for (std::size_t next = 0; next < poses.size(); ++next) {
                auto frame = oled::character_frame(engine, preset, true);
                oled::apply_character_viseme(frame, engine, preset, prev);
                oled::apply_character_viseme(frame, engine, preset, poses[next]);
                assert(frame == expected[next]);
                for (std::size_t page = 0; page < oled::kPages; ++page) {
                    for (std::size_t column = 0; column < oled::kWidth; ++column) {
                        if (page < first_page || page >= first_page + page_count ||
                            column < x || column >= x + width) {
                            assert(frame[page][column] == base[page][column]);
                        }
                    }
                }
            }
        }
    }
}
