// Llama 2 inference adapted from llama2.c by Andrej Karpathy.
// See llama2c-LICENSE for the upstream MIT license.
#include "tinystories.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr int kBos = 1;
constexpr int kEos = 2;
constexpr int kPeriod = 426;
constexpr int kFirstTextToken = 259;  // 3 special tokens and 256 byte tokens.
// "The little bird", encoded with tok512 and its leading space.
constexpr std::uint16_t kPrompt[] = {291, 376, 268, 315, 418};

float dot(const float* left, const float* right, int count)
{
    float result = 0.0f;
    for (int i = 0; i < count; ++i) {
        result += left[i] * right[i];
    }
    return result;
}

void matrix_vector(float* output, const float* input, const float* matrix, int columns, int rows)
{
    for (int row = 0; row < rows; ++row) {
        output[row] = dot(matrix + row * columns, input, columns);
    }
}

void rms_norm(float* output, const float* input, const float* weights, int count)
{
    const float scale = 1.0f / std::sqrt(dot(input, input, count) / count + 1e-5f);
    for (int i = 0; i < count; ++i) {
        output[i] = weights[i] * (scale * input[i]);
    }
}

void normalize_attention(float* scores, int count)
{
    const float largest = *std::max_element(scores, scores + count);
    float sum = 0.0f;
    for (int i = 0; i < count; ++i) {
        scores[i] = std::exp(scores[i] - largest);
        sum += scores[i];
    }
    for (int i = 0; i < count; ++i) {
        scores[i] /= sum;
    }
}

void rotate(float* vector, int count, int head_size, int offset, float cosine, float sine)
{
    for (int i = offset; i < count; i += head_size) {
        const float real = vector[i];
        const float imaginary = vector[i + 1];
        vector[i] = real * cosine - imaginary * sine;
        vector[i + 1] = real * sine + imaginary * cosine;
    }
}

bool displayable(std::string_view piece)
{
    constexpr std::string_view allowed =
        " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-,.!?";
    return !piece.empty() && piece.find_first_not_of(allowed) == std::string_view::npos;
}

bool ends_sentence(char character)
{
    return character == '.' || character == '!' || character == '?';
}

bool starts_sentence_piece(std::string_view piece)
{
    return piece.size() > 1 && piece.front() == ' ' &&
           piece[1] >= 'A' && piece[1] <= 'Z';
}

}  // namespace

bool tinystories::Model::load(std::span<const float> checkpoint, std::span<const char> tokenizer)
{
    embedding_ = nullptr;
    constexpr std::int32_t header[] = {kDim, kHidden, kLayers, kHeads, kKvHeads, kVocab, 512};
    static_assert(sizeof(float) == sizeof(std::int32_t));
    if (checkpoint.size_bytes() != kCheckpointBytes ||
        std::memcmp(checkpoint.data(), header, sizeof(header)) != 0 ||
        tokenizer.size() < 4) {
        return false;
    }

    tokenizer = tokenizer.subspan(4);  // Maximum token length.
    for (auto& piece : pieces_) {
        std::uint32_t length;
        constexpr std::size_t entry_header = sizeof(float) + sizeof(length);
        if (tokenizer.size() < entry_header) {
            return false;
        }
        std::memcpy(&length, tokenizer.data() + sizeof(float), sizeof(length));
        tokenizer = tokenizer.subspan(entry_header);
        if (length == 0 || length > tokenizer.size()) {
            return false;
        }
        piece = {tokenizer.data(), length};
        tokenizer = tokenizer.subspan(length);
    }
    if (!tokenizer.empty() || pieces_[291] != " The" || pieces_[376] != " little" ||
        pieces_[268] != " b" || pieces_[315] != "ir" || pieces_[418] != "d" || pieces_[kPeriod] != ".") {
        return false;
    }

    const float* cursor = checkpoint.data() + std::size(header);
    const auto take = [&cursor](int count) {
        const float* start = cursor;
        cursor += count;
        return start;
    };
    embedding_ = take(kVocab * kDim);
    attention_norm_ = take(kLayers * kDim);
    query_weights_ = take(kLayers * kDim * kDim);
    key_weights_ = take(kLayers * kDim * kKvDim);
    value_weights_ = take(kLayers * kDim * kKvDim);
    attention_output_ = take(kLayers * kDim * kDim);
    feed_forward_norm_ = take(kLayers * kDim);
    gate_weights_ = take(kLayers * kDim * kHidden);
    down_weights_ = take(kLayers * kHidden * kDim);
    up_weights_ = take(kLayers * kDim * kHidden);
    final_norm_ = cursor;
    return true;
}

void tinystories::Model::forward(int token, int position)
{
    float cosine[kHead / 2];
    float sine[kHead / 2];

    for (int i = 0; i < kHead / 2; ++i) {
        const float angle = position / std::pow(10000.0f, 2.0f * i / kHead);
        cosine[i] = std::cos(angle);
        sine[i] = std::sin(angle);
    }
    std::copy_n(embedding_ + token * kDim, kDim, hidden_);

    for (int layer = 0; layer < kLayers; ++layer) {
        float* key = keys_[layer][position];
        float* value = values_[layer][position];
        rms_norm(normalized_, hidden_, attention_norm_ + layer * kDim, kDim);
        matrix_vector(query_, normalized_, query_weights_ + layer * kDim * kDim, kDim, kDim);
        matrix_vector(key, normalized_, key_weights_ + layer * kDim * kKvDim, kDim, kKvDim);
        matrix_vector(value, normalized_, value_weights_ + layer * kDim * kKvDim, kDim, kKvDim);

        for (int i = 0; i < kHead / 2; ++i) {
            rotate(query_, kDim, kHead, 2 * i, cosine[i], sine[i]);
            rotate(key, kKvDim, kHead, 2 * i, cosine[i], sine[i]);
        }

        for (int head = 0; head < kHeads; ++head) {
            const int kv_offset = head / (kHeads / kKvHeads) * kHead;
            const float* head_query = query_ + head * kHead;
            for (int step = 0; step <= position; ++step) {
                attention_[step] = dot(head_query, keys_[layer][step] + kv_offset, kHead) /
                                  std::sqrt(static_cast<float>(kHead));
            }
            normalize_attention(attention_, position + 1);
            float* output = normalized_ + head * kHead;
            std::fill_n(output, kHead, 0.0f);
            for (int step = 0; step <= position; ++step) {
                const float* head_value = values_[layer][step] + kv_offset;
                for (int i = 0; i < kHead; ++i) {
                    output[i] += attention_[step] * head_value[i];
                }
            }
        }

        matrix_vector(projection_, normalized_, attention_output_ + layer * kDim * kDim, kDim, kDim);
        for (int i = 0; i < kDim; ++i) {
            hidden_[i] += projection_[i];
        }

        rms_norm(normalized_, hidden_, feed_forward_norm_ + layer * kDim, kDim);
        matrix_vector(gate_, normalized_, gate_weights_ + layer * kDim * kHidden, kDim, kHidden);
        matrix_vector(up_, normalized_, up_weights_ + layer * kDim * kHidden, kDim, kHidden);
        for (int i = 0; i < kHidden; ++i) {
            gate_[i] = (gate_[i] / (1.0f + std::exp(-gate_[i]))) * up_[i];
        }
        matrix_vector(projection_, gate_, down_weights_ + layer * kHidden * kDim, kHidden, kDim);
        for (int i = 0; i < kDim; ++i) {
            hidden_[i] += projection_[i];
        }
    }

    rms_norm(normalized_, hidden_, final_norm_, kDim);
    matrix_vector(logits_, normalized_, embedding_, kDim, kVocab);
}

int tinystories::Model::sample(std::uint32_t& seed, bool starts_sentence, bool allow_eos) const
{
    // Weighted sampling from the eight best printable continuations.
    std::array<int, 8> top;
    top.fill(-1);
    if (allow_eos) {
        top.front() = kEos;
    }
    for (int token = kFirstTextToken; token < kVocab; ++token) {
        const auto piece = pieces_[token];
        if (!displayable(piece) || (starts_sentence && !starts_sentence_piece(piece))) {
            continue;
        }
        auto slot = std::find_if(top.begin(), top.end(), [&](int candidate) {
            return candidate < 0 || logits_[token] > logits_[candidate];
        });
        if (slot != top.end()) {
            std::move_backward(slot, top.end() - 1, top.end());
            *slot = token;
        }
    }

    float total = 0.0f;
    std::array<float, 8> weights{};
    for (std::size_t i = 0; i < top.size() && top[i] >= 0; ++i) {
        weights[i] = std::exp((logits_[top[i]] - logits_[top.front()]) / 0.8f);
        total += weights[i];
    }
    seed = seed * 1664525u + 1013904223u;
    float choice = total * (static_cast<float>(seed >> 8) / 16777216.0f);
    for (std::size_t i = 0; i < top.size(); ++i) {
        choice -= weights[i];
        if (choice < 0.0f) {
            return top[i];
        }
    }
    return top.front() >= 0 ? top.front() : kEos;
}

bool tinystories::Model::append_prompt(Story& story, std::string_view prompt) const
{
    // Match printable vocabulary pieces from the start of the prompt. The
    // tokenizer represents a leading space even for the first visible word.
    Phrase input{};
    if (prompt.size() >= input.size()) {
        return false;
    }
    input.front() = ' ';
    std::copy(prompt.begin(), prompt.end(), input.begin() + 1);
    std::string_view remaining{input.data(), prompt.size() + 1};
    while (!remaining.empty()) {
        int best = 0;
        std::size_t length = 0;
        for (int token = kFirstTextToken; token < kVocab; ++token) {
            const auto piece = pieces_[token];
            if (piece.size() > length && remaining.starts_with(piece)) {
                best = token;
                length = piece.size();
            }
        }
        if (!length || story.size_ >= kContext - kMaxTurnTokens) {
            return false;
        }
        story.tokens_[story.size_++] = best;
        remaining.remove_prefix(length);
    }
    return true;
}

tinystories::Generation tinystories::Model::generate(Story& story, std::uint32_t seed,
                                                    void (*between_tokens)(),
                                                    std::string_view opening_prompt)
{
    Generation result;
    if (!embedding_) {
        return result;
    }

    // Work on a copy so a failed generation keeps the previous context.
    Story next = story;
    const bool opening = next.size_ == 0;
    if (opening) {
        next.tokens_[next.size_++] = kBos;
        if (opening_prompt.empty()) {
            opening_prompt = "The little bird";
            std::copy(std::begin(kPrompt), std::end(kPrompt), next.tokens_.begin() + next.size_);
            next.size_ += std::size(kPrompt);
        } else if (opening_prompt.size() >= result.phrase.size() - 1 ||
                   !append_prompt(next, opening_prompt)) {
            return result;
        }
    }

    // Keep BOS and evict whole sentences to leave room for the next turn.
    int first_sentence = 1;
    while (next.size_ - first_sentence + 1 > kContext - kMaxTurnTokens) {
        while (!ends_sentence(pieces_[next.tokens_[first_sentence++]].back())) {
        }
    }
    result.dropped = first_sentence - 1;
    if (result.dropped > 0) {
        std::move(next.tokens_.begin() + first_sentence, next.tokens_.begin() + next.size_,
                  next.tokens_.begin() + 1);
        next.size_ -= result.dropped;
    }
    const int context = next.size_;
    result.context = context;

    const std::size_t opening_length = opening ? opening_prompt.size() : 0;
    if (opening) {
        std::copy(opening_prompt.begin(), opening_prompt.end(), result.phrase.begin());
    }
    std::size_t length = opening_length;
    std::array<std::size_t, kMaxTurnTokens> token_ends{};
    bool complete = false;
    for (int position = 0; position < context + kMaxTurnTokens - 1; ++position) {
        forward(next.tokens_[position], position);
        ++result.steps;
        if (between_tokens) {
            between_tokens();
        }
        if (position + 1 < context) {
            continue;
        }

        const bool starts_sentence = !opening && next.size_ == context;
        const int token = sample(seed, starts_sentence, next.size_ > context);
        ++result.sampled;
        if (token == kEos) {
            break;
        }
        auto piece = pieces_[token];
        if (starts_sentence) {
            piece.remove_prefix(1);  // Keep the separator in history only.
        }
        complete = ends_sentence(piece.back());
        const auto limit = result.phrase.size() - (complete ? 1 : 2);
        if (length + piece.size() > limit) {
            // Discard the partial word when the rejected token would extend it.
            if (piece.front() != ' ' && !ends_sentence(piece.front())) {
                while (length > opening_length && result.phrase[length - 1] != ' ') {
                    --length;
                }
            }
            complete = false;
            break;
        }
        std::copy(piece.begin(), piece.end(), result.phrase.begin() + length);
        length += piece.size();
        token_ends[next.size_ - context] = length;
        next.tokens_[next.size_++] = token;
        if (complete) {
            break;
        }
    }

    if (!complete) {
        // Trim both the preview and the retained tokens at the same boundary.
        // Leave one token slot for the terminator if the turn used its budget.
        while (next.size_ > context) {
            const auto end = token_ends[next.size_ - context - 1];
            const char last = result.phrase[end - 1];
            if (end <= length && last != ' ' && last != ',' && last != '-' &&
                next.size_ < context + kMaxTurnTokens) {
                length = end;
                break;
            }
            --next.size_;
        }
        if (next.size_ == context) {
            result.phrase[0] = '\0';
            return result;
        }
        result.phrase[length++] = '.';
        next.tokens_[next.size_++] = kPeriod;
    }
    result.phrase[length] = '\0';
    story = next;
    return result;
}
