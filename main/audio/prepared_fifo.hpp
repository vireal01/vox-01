#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "formant_presets.hpp"
#include "pcm_audio.hpp"
#include "rhythm_scheduler.hpp"
#include "text/phrase.hpp"
#include "text/topic.hpp"
#include "voice_presets.hpp"
#include "viseme.hpp"

namespace phrase_bank {

struct Selection {
    topics::Topic topic = topics::Topic::cyberpunk;
    voice::PresetId preset = voice::kDefaultPreset;
    std::uint32_t revision = 0;
    std::uint32_t topic_revision = 0;
    voice::Engine engine = voice::Engine::pico;
    voice::ToolsPreset tools_preset = voice::ToolsPreset::psola;
    std::uint32_t controls_revision = 0;
    std::optional<voice_experiment::RhythmConfig> rhythm;
    std::size_t formant_preset = voice::kDefaultFormantPreset;
    bool panel_fx = false;
    bool operator==(const Selection&) const = default;
};

struct PreparedPhrase {
    text_generator::Phrase text{};
    PcmAudio audio{};
    std::uint32_t id = 0;
    Selection selection{};
    voice_experiment::VisemeTimeline visemes{};

    bool matches(Selection active) const { return selection == active; }
};

struct PendingText {
    text_generator::Phrase text{};
    text_generator::Phrase fallback{};  // Optional backup for a fresh render.
};

// The caller serializes access and owns each PCM entry until publication succeeds.
template <typename Entry>
class PreparedFifo {
public:
    static constexpr std::size_t kCapacity = 2;

    Selection selection() const { return selection_; }
    std::size_t size() const { return size_; }
    PendingText next_text() const { return pending_.front(); }

    template <typename Invalidate>
    bool select(topics::Topic topic, voice::PresetId preset, Invalidate invalidate,
                voice::Engine engine = voice::Engine::pico,
                voice::ToolsPreset tools_preset = voice::ToolsPreset::psola,
                std::uint32_t controls_revision = 0,
                std::optional<voice_experiment::RhythmConfig> rhythm = {},
                std::size_t formant_preset = voice::kDefaultFormantPreset, bool panel_fx = false)
    {
        if (selection_.topic == topic && selection_.preset == preset && selection_.engine == engine &&
            selection_.tools_preset == tools_preset && selection_.controls_revision == controls_revision &&
            selection_.rhythm == rhythm && selection_.formant_preset == formant_preset && selection_.panel_fx == panel_fx) {
            return false;
        }
        const bool topic_changed = selection_.topic != topic;
        selection_ = {topic, preset, selection_.revision + 1,
                      selection_.topic_revision + topic_changed, engine, tools_preset, controls_revision, rhythm, formant_preset, panel_fx};
        if (topic_changed) {
            pending_ = {};
            pending_count_ = 0;
            while (size_ > 0) {
                invalidate(take());
            }
        } else {
            // Previously ready phrases come before text that was still waiting for PCM.
            if (size_ > 0) {
                std::move_backward(pending_.begin(), pending_.begin() + pending_count_,
                                   pending_.begin() + pending_count_ + size_);
            }
            pending_count_ += size_;
            std::size_t index = 0;
            while (size_ > 0) {
                pending_[index++] = {invalidate(take()), {}};
            }
            for (; index < pending_count_; ++index) {
                pending_[index].fallback = {};
            }
        }
        return true;
    }

    bool offer_text(Selection request, const text_generator::Phrase& text,
                    const text_generator::Phrase& fallback = {})
    {
        if (request.topic_revision != selection_.topic_revision ||
            size_ + pending_count_ == kCapacity || !text.front()) {
            return false;
        }
        pending_[pending_count_++] = {text, request == selection_ ? fallback : text_generator::Phrase{}};
        return true;
    }

    bool publish(Selection request, Entry entry)
    {
        if (request != selection_ || pending_count_ == 0) {
            return false;
        }
        pending_.front() = std::exchange(pending_.back(), PendingText{});
        --pending_count_;
        entries_[size_++] = entry;
        return true;
    }

    // Drop a failed render only if it still belongs to the active selection.
    bool discard_text(Selection request)
    {
        if (request != selection_ || pending_count_ == 0) {
            return false;
        }
        pending_.front() = std::exchange(pending_.back(), PendingText{});
        --pending_count_;
        return true;
    }

    Entry take()
    {
        if (size_ == 0) {
            return {};
        }
        const auto first = entries_.front();
        entries_.front() = std::exchange(entries_.back(), Entry{});
        --size_;
        return first;
    }

private:
    Selection selection_{};
    std::array<Entry, kCapacity> entries_{};
    std::array<PendingText, kCapacity> pending_{};
    std::size_t size_ = 0;
    std::size_t pending_count_ = 0;
};

}  // namespace phrase_bank
