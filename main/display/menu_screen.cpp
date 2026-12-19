#include "menu_screen.hpp"

#include "eye_artwork.hpp"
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
                            bool bank_ok, unsigned beat, bool pending, voice_experiment::PlanStatus rhythm_status)
{
    Frame frame{};
    if (state.external_prompt()) {
        centered(frame, 10, "Switch to external");
        centered(frame, 23, "clock?");
        draw_text(frame, 24, 43, state.external_yes() ? "> YES" : "  YES");
        draw_text(frame, 72, 43, state.external_yes() ? "  NO" : "> NO");
        return frame;
    }
    invert_rect(frame, 4, 12, 120, 1);

    constexpr std::array<std::string_view, 3> sync_names{"FREE", "BEAT", "RHYTHM"};
    constexpr std::array<std::string_view, 4> pattern_names{"WHOLE", "WORDS", "SYLLABLES", "SPARSE"};
    const auto sync_name = sync_names[static_cast<std::size_t>(state.sync())];
    const auto pattern_name = pattern_names[state.rhythm_pattern_index()];
    char length[12];
    std::snprintf(length, sizeof(length), "%d BEATS", state.rhythm_beats());
    char grid[8];
    std::snprintf(grid, sizeof(grid), "1/%d", state.rhythm_grid());
    if (state.screen() == menu::Screen::clock) {
        draw_text(frame, 5, 2, "CLOCK");
        if (beat % 2) invert_rect(frame, 118, 2, 5, 5);
        constexpr std::array<std::string_view, 7> labels{
            "SOURCE", "BPM", "SYNC", "LENGTH", "GRID", "PATTERN", "METRONOME",
        };
        char bpm[8]; std::snprintf(bpm, sizeof(bpm), "%d", state.active_bpm());
        const std::array<std::string_view, 7> values{
            state.external() ? "EXT" : "INT", bpm, sync_name, length, grid, pattern_name,
            state.metronome_enabled() ? "ON" : "OFF",
        };
        const auto cursor = static_cast<std::size_t>(state.clock_row());
        const std::size_t first = cursor >= 4 ? cursor - 3 : 0;
        for (std::size_t i = 0; i < 4; ++i) {
            const auto row = first + i, y = 16 + 9 * i;
            draw_text(frame, 6, y, labels[row]); right(frame, y, values[row]);
            if (row == cursor) invert_rect(frame, 4, y - 1, 120, 9);
        }
        invert_rect(frame, 4, 53, 120, 1); centered(frame, 56, "HOLD TO GO BACK");
        return frame;
    }
    if (state.screen() == menu::Screen::sync || state.screen() == menu::Screen::length ||
        state.screen() == menu::Screen::grid || state.screen() == menu::Screen::pattern) {
        const auto screen = state.screen();
        draw_text(frame, 5, 2, screen == menu::Screen::sync ? "SYNC" :
                  screen == menu::Screen::length ? "LENGTH" :
                  screen == menu::Screen::grid ? "GRID" : "PATTERN");
        centered(frame, 28, screen == menu::Screen::sync ? sync_name :
                 screen == menu::Screen::length ? std::string_view(length) :
                 screen == menu::Screen::grid ? std::string_view(grid) : pattern_name);
        centered(frame, 56, "PRESS TO CONFIRM"); return frame;
    }
    if (state.screen() == menu::Screen::bpm || state.screen() == menu::Screen::source || state.screen() == menu::Screen::volume) {
        const bool bpm_screen = state.screen() == menu::Screen::bpm;
        const bool source_screen = state.screen() == menu::Screen::source;
        draw_text(frame, 5, 2, bpm_screen ? "INTERNAL BPM" : source_screen ? "SOURCE" : "VOLUME");
        char value[16];
        if (source_screen) std::snprintf(value, sizeof(value), "%s",
            state.candidate_source() == musical_clock::Source::external ? "EXTERNAL" : "INTERNAL");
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
        const auto first = page * topics::kPerPage;
        const auto count = std::min(topics::kPerPage, topics::kNames.size() - first);
        for (std::size_t cell = 0; cell < count; ++cell) {
            const auto x = cell % 2 == 0 ? 4 : 67;
            const auto y = 16 + 10 * (cell / 2);
            draw_text(frame, x + 3, y, topics::kNames[first + cell]);
            if (cell == cursor % topics::kPerPage) {
                invert_rect(frame, x, y - 1, 57, 9);
            }
        }
        return frame;
    }

    draw_text(frame, 5, 2, "VOX-01");
    if (pending || playing || ready > 0) {
        right(frame, 2, pending ? "PENDING" : playing ? "PLAYING" : "READY");
    }
    constexpr std::array<std::string_view, 4> labels{"VOICE", "TOPIC", "DIRECTION", "CLOCK"};
    char clock_value[16]; std::snprintf(clock_value, sizeof(clock_value), "%d %s", state.active_bpm(), state.external() ? "EXT" : "INT");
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
    auto status = bank_ok ? statuses[ready] : std::string_view{"BANK ERROR"};
    if (bank_ok && ready == 0 && state.sync() == menu::Sync::rhythm) {
        using voice_experiment::PlanStatus;
        if (rhythm_status == PlanStatus::unsupported_engine) status = "UNSUPPORTED";
        else if (rhythm_status == PlanStatus::capacity_exceeded || rhythm_status == PlanStatus::no_fit ||
                 rhythm_status == PlanStatus::unsupported_word)
            status = "NO FIT";
        else status = "NOT READY";
    }
    centered(frame, 55, status);
    return frame;
}

oled::Frame oled::character_frame(voice::Engine engine, voice::ToolsPreset tools_preset, bool)
{
    if (engine == voice::Engine::tinyttstools && tools_preset == voice::ToolsPreset::formant)
        return unpack(viseme_art::formant_base);
    if (engine == voice::Engine::tinyttstools) return unpack(viseme_art::psola_base);
    return unpack(viseme_art::pico_base);
}

namespace {

struct EyeRegion {
    std::array<std::size_t, 4> rect{};
    const std::uint8_t* background = nullptr;
    const oled::eye_art::Pupil* pupils = nullptr;
};

template <std::size_t Width>
constexpr EyeRegion eye_region(const oled::eye_art::EyeAsset<Width>& asset)
{
    return {{asset.x, Width, asset.page, 1}, asset.background.data(), asset.pupils.data()};
}

template <std::size_t Width>
constexpr bool valid_eyes(const oled::eye_art::EyeAsset<Width>& asset)
{
    if (asset.page >= 4 || asset.x + Width > oled::kWidth) return false;
    for (const auto& pupil : asset.pupils) {
        for (std::size_t dy = 0; dy < pupil.rows.size(); ++dy) {
            if ((pupil.y + dy) / 8 != asset.page) return false;
            for (const auto x : pupil.x) {
                for (std::size_t dx = 0; dx < 8; ++dx) {
                    if ((pupil.rows[dy] & (1u << dx)) &&
                        (x + dx < asset.x || x + dx >= asset.x + Width)) return false;
                }
            }
        }
    }
    return true;
}

static_assert(valid_eyes(oled::eye_art::pico));
static_assert(valid_eyes(oled::eye_art::formant));
static_assert(valid_eyes(oled::eye_art::psola));

EyeRegion character_eyes(voice::Engine engine, voice::ToolsPreset preset)
{
    using namespace oled::eye_art;
    if (engine == voice::Engine::pico) return eye_region(pico);
    if (engine == voice::Engine::tinyttstools)
        return preset == voice::ToolsPreset::formant ? eye_region(formant) : eye_region(psola);
    return {};
}

}  // namespace

std::array<std::size_t, 4> oled::eye_rect(voice::Engine engine, voice::ToolsPreset tools_preset)
{
    return character_eyes(engine, tools_preset).rect;
}

void oled::apply_character_gaze(Frame& frame, voice::Engine engine, voice::ToolsPreset tools_preset,
                               Gaze gaze)
{
    const auto eyes = character_eyes(engine, tools_preset);
    const auto index = static_cast<std::size_t>(gaze);
    if (!eyes.background || index >= 3) return;
    const auto [x, width, page, pages] = eyes.rect;
    auto& row = frame[page];
    std::copy_n(eyes.background, width, row.begin() + x);
    for (std::size_t eye = 0; eye < 2; ++eye) {
        const auto& pupil = eyes.pupils[eye];
        for (std::size_t dy = 0; dy < pupil.rows.size(); ++dy) {
            const auto pixel = static_cast<std::uint8_t>(1u << ((pupil.y + dy) % 8));
            for (std::size_t dx = 0; dx < 8; ++dx) {
                if (pupil.rows[dy] & (1u << dx)) row[pupil.x[index] + dx] |= pixel;
            }
        }
    }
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
    const auto apply = [&](const auto& base, const auto& wide_open, const auto& spread,
                           const auto& rounded, const auto& teeth) {
        using voice_experiment::Viseme;
        const auto put = [&](const auto& patch) {
            for (std::size_t p = 0; p < rect[3]; ++p) {
                std::copy_n(patch.begin() + p * rect[1], rect[1],
                            frame[rect[2] + p].begin() + rect[0]);
            }
        };
        switch (mouth) {
            case Viseme::closed:
                for (std::size_t p = 0; p < rect[3]; ++p) {
                    const auto page = rect[2] + p;
                    std::copy_n(base.begin() + page * kWidth + rect[0], rect[1],
                                frame[page].begin() + rect[0]);
                }
                break;
            case Viseme::wide_open: put(wide_open); break;
            case Viseme::spread: put(spread); break;
            case Viseme::rounded: put(rounded); break;
            case Viseme::teeth: put(teeth); break;
        }
    };
    using namespace viseme_art;
    if (engine == voice::Engine::tinyttstools && tools_preset == voice::ToolsPreset::formant) {
        apply(formant_base, formant_wide_open, formant_spread, formant_rounded, formant_teeth);
    } else if (engine == voice::Engine::tinyttstools) {
        apply(psola_base, psola_wide_open, psola_spread, psola_rounded, psola_teeth);
    } else {
        apply(pico_base, pico_wide_open, pico_spread, pico_rounded, pico_teeth);
    }
}
