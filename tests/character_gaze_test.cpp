#include "display/menu_screen.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

namespace {
using oled::Gaze;
using voice::Engine;
using voice::ToolsPreset;
using voice_experiment::Viseme;

template <typename Buffer>
void read_bytes(const std::filesystem::path& path, Buffer& bytes)
{
    std::ifstream input(path, std::ios::binary);
    input.read(reinterpret_cast<char*>(&bytes), sizeof(bytes));
    assert(input && input.peek() == std::char_traits<char>::eof());
}

void check_region(const oled::Frame& before, const oled::Frame& after,
                  const std::array<std::size_t, 4>& rect)
{
    const auto [x, width, first, pages] = rect;
    for (std::size_t page = 0; page < oled::kPages; ++page) {
        for (std::size_t column = 0; column < oled::kWidth; ++column) {
            if (page < first || page >= first + pages || column < x || column >= x + width)
                assert(before[page][column] == after[page][column]);
        }
    }
}

void check_clock()
{
    oled::GazeClock clock;
    assert(clock.update(0) == Gaze::center);
    constexpr std::array sequence{Gaze::left, Gaze::center, Gaze::right, Gaze::center,
                                  Gaze::left, Gaze::center, Gaze::right, Gaze::center};
    for (unsigned index = 0; index < sequence.size(); ++index) {
        assert(clock.update(index + 1) == sequence[index]);
        assert(clock.update(index + 1) == sequence[index]);
    }
    assert(clock.update(11) == Gaze::right);
    assert(clock.update(11) == Gaze::right);
    const auto last = std::numeric_limits<unsigned>::max();
    assert(clock.update(last) == sequence[(last - 1) % sequence.size()]);
    assert(clock.update(0) == sequence[last % sequence.size()]);
    assert(clock.update(1) == sequence[(static_cast<std::uint64_t>(last) + 1) % sequence.size()]);
}
}  // namespace

int main(int argc, char** argv)
{
    assert(argc == 2);
    check_clock();
    struct Character {
        const char* name;
        Engine engine;
        ToolsPreset preset;
        std::array<std::size_t, 4> eyes;
        std::array<std::size_t, 4> mouth;
    };
    constexpr std::array characters{
        Character{"pico", Engine::pico, ToolsPreset::formant, {56, 21, 3, 1}, {52, 24, 4, 3}},
        Character{"formant", Engine::tinyttstools, ToolsPreset::formant, {42, 42, 2, 1}, {34, 58, 4, 4}},
        Character{"psola", Engine::tinyttstools, ToolsPreset::psola, {48, 30, 2, 1}, {50, 27, 4, 4}},
    };
    constexpr std::array gaze_names{"left", "center", "right"};
    constexpr std::array poses{Viseme::closed, Viseme::wide_open, Viseme::spread,
                               Viseme::rounded, Viseme::teeth};
    constexpr std::array pose_names{"closed", "wide_open", "spread", "rounded", "teeth"};

    for (const auto& [name, engine, preset, eyes, mouth] : characters) {
        const auto root = std::filesystem::path(argv[1]) / name;
        const auto base = oled::character_frame(engine, preset, true);
        const auto idle = oled::character_frame(engine, preset, false);
        oled::Frame reference{};
        read_bytes(root / "source_closed.bin", reference);
        assert(base == reference && idle == reference);
        assert(oled::eye_rect(engine, preset) == eyes);
        assert(oled::mouth_rect(engine, preset) == mouth);

        std::array<oled::Frame, gaze_names.size() * poses.size()> golden{};
        const auto [x, width, first, pages] = mouth;
        for (std::size_t g = 0; g < gaze_names.size(); ++g) {
            oled::Frame gaze_reference{};
            read_bytes(root / (std::string(gaze_names[g]) + ".bin"), gaze_reference);
            for (std::size_t m = 0; m < poses.size(); ++m) {
                auto& frame = golden[g * poses.size() + m];
                frame = gaze_reference;
                std::ifstream patch(root / ("mouth_" + std::string(pose_names[m]) + "_reference.bin"),
                                    std::ios::binary);
                for (std::size_t page = first; page < first + pages; ++page)
                    patch.read(reinterpret_cast<char*>(frame[page].data() + x), width);
                assert(patch && patch.peek() == std::char_traits<char>::eof());
            }
        }

        for (std::size_t previous = 0; previous < golden.size(); ++previous) {
            auto initial = base;
            oled::apply_character_gaze(initial, engine, preset, static_cast<Gaze>(previous / poses.size()));
            oled::apply_character_viseme(initial, engine, preset, poses[previous % poses.size()]);
            assert(initial == golden[previous]);
            for (std::size_t next = 0; next < golden.size(); ++next) {
                const auto gaze = static_cast<Gaze>(next / poses.size());
                const auto pose = poses[next % poses.size()];
                auto eyes_first = initial;
                oled::apply_character_gaze(eyes_first, engine, preset, gaze);
                check_region(initial, eyes_first, eyes);
                auto mouth_first = initial;
                oled::apply_character_viseme(mouth_first, engine, preset, pose);
                check_region(initial, mouth_first, mouth);
                oled::apply_character_viseme(eyes_first, engine, preset, pose);
                oled::apply_character_gaze(mouth_first, engine, preset, gaze);
                assert(eyes_first == golden[next] && mouth_first == golden[next]);
            }
        }
        auto invalid = base;
        oled::apply_character_gaze(invalid, engine, preset, static_cast<Gaze>(255));
        assert(invalid == base);
    }
    auto unsupported = oled::character_frame(Engine::cmu, ToolsPreset::formant, false);
    const auto before = unsupported;
    oled::apply_character_gaze(unsupported, Engine::cmu, ToolsPreset::formant, Gaze::left);
    assert(unsupported == before);
    assert(oled::eye_rect(Engine::cmu, ToolsPreset::formant)[1] == 0);
}
