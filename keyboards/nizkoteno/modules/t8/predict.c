#include "predict.h"

#include <string.h>

#include "nizkoteno_t8_data.h"

static const uint8_t *word(unsigned id) {
    return t8_word_data + t8_offsets[id];
}

static int compare_groups(const uint8_t *candidate, const uint8_t *groups, size_t length) {
    size_t common = candidate[0] < length ? candidate[0] : length;
    for (size_t i = 0; i < common; ++i) {
        int difference = t8_letter_group[candidate[i + 2]] - groups[i];
        if (difference)
            return difference;
    }
    return (int)candidate[0] - (int)length;
}

static unsigned lower_bound(const uint8_t *groups, size_t length) {
    unsigned first = 0, last = T8_WORD_COUNT;
    while (first < last) {
        unsigned mid = (first + last) / 2;
        if (compare_groups(word(mid), groups, length) < 0)
            first = mid + 1;
        else
            last = mid;
    }
    return first;
}

static unsigned word_id(const uint8_t *text) {
    uint8_t groups[T8_WORD_MAX];
    size_t length = strlen((const char *)text);
    if (!length || length > T8_WORD_MAX)
        return T8_WORD_COUNT;
    for (size_t i = 0; i < length; ++i)
        groups[i] = t8_letter_group[text[i]];

    for (unsigned id = lower_bound(groups, length); id < T8_WORD_COUNT; ++id) {
        const uint8_t *candidate = word(id);
        if (compare_groups(candidate, groups, length))
            break;
        if (!memcmp(candidate + 2, text, length))
            return id;
    }
    return T8_WORD_COUNT;
}

static unsigned lower_bound_bigram(uint64_t key) {
    unsigned first = 0, last = T8_BIGRAM_COUNT;
    while (first < last) {
        unsigned mid = (first + last) / 2;
        if (t8_bigram_keys[mid] < key)
            first = mid + 1;
        else
            last = mid;
    }
    return first;
}

void t8_predict(const uint8_t *groups, size_t length, const uint8_t *previous, const int8_t *neural, uint8_t *output) {
    output[0] = 0;
    if (!length || length > T8_WORD_MAX)
        return;

    unsigned first = lower_bound(groups, length);
    if (first == T8_WORD_COUNT || compare_groups(word(first), groups, length))
        return;

    unsigned before = word_id(previous);
    uint64_t key = ((uint64_t)before << T8_ID_BITS) | first;
    unsigned bigram = before < T8_WORD_COUNT ? lower_bound_bigram(key) : T8_BIGRAM_COUNT;
    const uint8_t *winner = word(first);
    int best_score = -1;
    for (unsigned id = first; id < T8_WORD_COUNT; ++id, ++key) {
        const uint8_t *candidate = word(id);
        if (compare_groups(candidate, groups, length))
            break;
        int score = candidate[1];
        if (bigram < T8_BIGRAM_COUNT && t8_bigram_keys[bigram] == key)
            score += t8_bigram_scores[bigram++];
        if (neural)
            score += neural[candidate[2]];
        if (score > best_score) {
            best_score = score;
            winner = candidate;
        }
    }

    memcpy(output, winner + 2, length);
    output[length] = 0;
}

uint8_t t8_group_leader(uint8_t group) {
    return t8_group_letter[group];
}
