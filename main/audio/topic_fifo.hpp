#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "text/topic.hpp"

namespace phrase_bank {

struct Selection {
    topics::Topic topic = topics::Topic::water;
    std::uint32_t revision = 0;
    bool operator==(const Selection&) const = default;
};

// The caller serializes access and owns each entry until publication succeeds.
template <typename Entry>
class TopicFifo {
public:
    static constexpr std::size_t kCapacity = 2;

    Selection selection() const { return selection_; }
    std::size_t size() const { return size_; }

    template <typename Release>
    bool select(topics::Topic topic, Release release)
    {
        if (selection_.topic == topic) {
            return false;
        }
        selection_ = {topic, selection_.revision + 1};
        while (size_ > 0) {
            release(take());
        }
        return true;
    }

    bool publish(Selection selection, Entry entry)
    {
        if (selection != selection_ || size_ == kCapacity) {
            return false;
        }
        entries_[size_++] = entry;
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
    std::size_t size_ = 0;
};

}  // namespace phrase_bank
