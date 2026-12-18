#include "audio/experiment_tools.hpp"

#include <algorithm>
#include <cassert>
#include <string>
#include <vector>

using namespace voice_experiment;

int main() {
    AnalyzedPhrase phrase;
    assert(analyze_phrase("Digital connection", phrase) == PlanStatus::ok);
    assert(phrase.words.size() == 2);
    assert(phrase.syllables.size() == 6);

    const auto formant = duration_profile(DurationEngine::formant);
    SpeechPlan plan;
    RhythmConfig config;
    assert(schedule(phrase, config, formant, 16000, 160000, plan) == PlanStatus::ok);
    assert(plan.total_samples == 32000);
    assert(plan.phones.size() == phrase.phones.size());
    std::uint32_t cursor = 0;
    for (const auto& event : plan.events) {
        assert(event.start_sample == cursor && event.end_sample > cursor);
        cursor = event.end_sample;
    }
    assert(cursor == plan.total_samples);
    for (std::size_t i = 0; i < plan.phones.size(); ++i) {
        const auto bounds = formant.for_phone(phrase.phones[i].name());
        assert(plan.phones[i].duration_ms >= bounds.min_ms);
        assert(plan.phones[i].duration_ms <= bounds.max_ms);
    }

    for (auto vocoder : {Vocoder::formant, Vocoder::psola}) {
        const auto engine = vocoder == Vocoder::formant ? DurationEngine::formant : DurationEngine::psola;
        for (auto pattern : {RhythmPattern::words, RhythmPattern::syllables, RhythmPattern::whole,
                             RhythmPattern::sparse}) {
            config.pattern = pattern;
            assert(schedule(phrase, config, duration_profile(engine), 16000, 160000, plan) == PlanStatus::ok);
            std::vector<std::int16_t> pcm(plan.total_samples, 1);
            VisemeTimeline timeline;
            const auto render = render_tools(vocoder, phrase, plan, PhonemeParams{180.0f, 1.8f},
                                             pcm, nullptr, nullptr, &timeline);
            assert(render.ok && render.samples == 32000);
            assert(timeline.size && timeline.at(plan.total_samples) == Viseme::closed);
            for (const auto& event : plan.events) {
                if (event.begin_phone == event.end_phone) {
                    assert(std::all_of(pcm.begin() + event.start_sample, pcm.begin() + event.end_sample,
                                       [](auto sample) { return sample == 0; }));
                }
            }
        }
    }

    config.beats = 12;
    config.pattern = RhythmPattern::sparse;
    assert(schedule(phrase, config, formant, 16000, 160000, plan) == PlanStatus::ok);
    assert(plan.total_samples == 96000);
    assert(std::any_of(plan.events.begin(), plan.events.end(), [&](const auto& event) {
        return event.begin_phone == phrase.words[1].begin && event.start_sample == 64000 &&
               event.begin_phone < event.end_phone;
    }));

    config.bpm = 123;
    config.beats = 4;
    config.pattern = RhythmPattern::words;
    assert(schedule(phrase, config, formant, 16000, 160000, plan) == PlanStatus::ok);
    assert(plan.total_samples == 31220);
    const auto boundary = plan.phones[phrase.words[1].begin].start_sample;
    assert(schedule(phrase, config, formant, 16000, 160000, plan) == PlanStatus::ok);
    assert(plan.phones[phrase.words[1].begin].start_sample == boundary);
    bool grid_aligned = false;
    for (unsigned tick = 2; tick < 16; tick += 2) {
        grid_aligned |= boundary == (std::uint64_t{tick} * 60 * 16000 + 246) / 492;
    }
    assert(grid_aligned);

    config.bpm = 40;
    config.beats = 8;
    assert(schedule(phrase, config, formant, 16000, 160000, plan) == PlanStatus::capacity_exceeded);
    config.bpm = 240;
    config.beats = 1;
    assert(schedule(phrase, config, formant, 16000, 160000, plan) == PlanStatus::no_fit);
    assert(schedule(phrase, config, formant, 0xffffffff, 160000, plan) == PlanStatus::capacity_exceeded);

    assert(analyze_phrase("Hello! World", phrase) == PlanStatus::ok);
    assert(phrase.words.size() == 2 && phrase.words[0].punctuation_after);
    for (const auto& phone : phrase.phones) assert(phone.name() != "SP" && phone.name() != "SIL");
    assert(analyze_phrase("...", phrase) == PlanStatus::unsupported_word);
    assert(analyze_phrase(std::string(512, 'a'), phrase) == PlanStatus::capacity_exceeded);
}
