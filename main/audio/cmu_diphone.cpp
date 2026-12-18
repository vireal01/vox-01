#include "cmu_diphone.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "TinyTTSTools/Basic/StringUtils.h"
#include "TinyTTSTools/Basic/Tokenizer.h"
#include "TinyTTSTools/G2P/G2PDictionaryAndRulesModel.h"
#include "TinyTTSTools/Data/dictionary/CompactCmuDictionaryEN_data.h"

namespace cmu_diphone {
namespace {
constexpr std::size_t kHeader = 12;
constexpr std::size_t kRecord = 16;
constexpr std::size_t kFade = 128;
std::uint32_t read32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 |
           std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24;
}
std::string phone(std::string value) {
    if (!value.empty() && value.back() >= '0' && value.back() <= '2') {
        if (value == "AH0") return "ax";
        value.pop_back();
    }
    for (auto& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}
struct Unit { const std::uint8_t* data = nullptr; std::size_t samples = 0; };
Unit find(std::span<const std::uint8_t> bank, std::uint32_t count,
          const std::string& a, const std::string& b) {
    if (a.size() > 3 || b.size() > 3) return {};
    const auto data_start = kHeader + std::size_t(count) * kRecord;
    for (std::size_t i = 0; i < count; ++i) {
        const auto* r = bank.data() + kHeader + i * kRecord;
        char left[4]{}, right[4]{};
        std::memcpy(left, r, 4); std::memcpy(right, r + 4, 4);
        if (left[3] || right[3]) return {};
        if (a != left || b != right) continue;
        const auto offset = std::size_t(read32(r + 8));
        const auto samples = std::size_t(read32(r + 12));
        if (offset > bank.size() - data_start || samples > (bank.size() - data_start - offset)/2) return {};
        return {bank.data() + data_start + offset, samples};
    }
    return {};
}
std::int16_t sample(const std::uint8_t* p) {
    return static_cast<std::int16_t>(std::uint16_t(p[0]) | std::uint16_t(p[1]) << 8);
}
}
Result render(std::span<const std::uint8_t> bank, std::string_view text,
              std::span<std::int16_t> output) {
    if (bank.size() < kHeader || std::memcmp(bank.data(), "VXD1", 4) || read32(bank.data()+4) != 16000) return {};
    const auto count = read32(bank.data()+8);
    if (count > (bank.size() - kHeader)/kRecord) return {};
    if (text.empty() || text.size() > 127) return {Result::Error::invalid_text};
    G2PDictionaryAndRulesModel g2p;
    g2p.getDictionaryModel().useCompactDictionary(COMPACT_CMUDICT_EN);
    std::vector<std::string> phones{"pau"};
    for (const auto& word : Tokenizer::tokenize(std::string(text))) {
        if (word == ".") continue;
        const auto words = StringUtils::split(g2p.wordToPhonemes(word), ' ');
        for (const auto& word_phone : words) if (!word_phone.empty()) phones.push_back(phone(word_phone));
    }
    if (phones.size() < 2 || phones.size() > 256) return {Result::Error::invalid_text};
    phones.emplace_back("pau");
    std::size_t used = 0;
    const auto append = [&](Unit unit) {
        if (!unit.data || !unit.samples) return Result::Error::missing_pair;
        const auto fade = std::min({kFade, used, unit.samples});
        if (unit.samples - fade > output.size() - used) return Result::Error::overflow;
        for (std::size_t j = 0; j < fade; ++j) {
            const auto prior = static_cast<std::int32_t>(output[used-fade+j]);
            const auto next = static_cast<std::int32_t>(sample(unit.data+2*j));
            output[used-fade+j] = static_cast<std::int16_t>((prior * std::int32_t(fade-j) + next * std::int32_t(j)) / std::int32_t(fade));
        }
        for (std::size_t j = fade; j < unit.samples; ++j) output[used++] = sample(unit.data+2*j);
        return Result::Error::none;
    };
    for (std::size_t i = 1; i < phones.size(); ++i) {
        const auto unit = find(bank, count, phones[i-1], phones[i]);
        if (unit.data) {
            const auto error = append(unit);
            if (error != Result::Error::none) return {error, used};
            continue;
        }
        // Missing transition: bridge via recorded silence where both halves exist.
        if (phones[i-1] == "pau" || phones[i] == "pau") return {Result::Error::missing_pair, used};
        const auto before = find(bank, count, phones[i-1], "pau");
        const auto after = find(bank, count, "pau", phones[i]);
        if (!before.data || !after.data) return {Result::Error::missing_pair, used};
        auto error = append(before);
        if (error == Result::Error::none) error = append(after);
        if (error != Result::Error::none) return {error, used};
    }
    return {Result::Error::none, used};
}
}
