#include "studio_typo.h"
#include "model.h"

#include <math.h>
#include <string.h>

extern const uint8_t studio_typo_words[];

// The makes-sense US QWERTY adjacency table and typo scoring weights.
// See completion/README.md for the pinned rules and dictionary sources.
static const uint32_t neighbors[26] = {
    0x2450000, 0x02020c0, 0x0a00028, 0x0860034, 0x0460008, 0x02a004c, 0x12800a2, 0x1102242, 0x0104600,
    0x0103580, 0x0005b00, 0x000c400, 0x0002600, 0x0001282, 0x0008d00, 0x0004800, 0x0400001, 0x0080038,
    0x2c00019, 0x1020060, 0x1000380, 0x0000066, 0x0050011, 0x204000c, 0x01800c0, 0x0840001,
};

typedef enum { NO_EDIT, LIKELY_SLIP, UNLIKELY_SLIP } edit_kind_t;

static bool adjacent(char a, char b) {
    return (neighbors[a - 'a'] & (1UL << (b - 'a'))) != 0;
}

static edit_kind_t classify(const char *typed, unsigned typed_length, const char *word, unsigned length) {
    unsigned at = 0;
    while (at < length && at < typed_length && typed[at] == word[at])
        ++at;
    if (length == typed_length && at < length) {
        if (!memcmp(typed + at + 1, word + at + 1, length - at - 1))
            return adjacent(word[at], typed[at]) ? LIKELY_SLIP : UNLIKELY_SLIP;
        if (at + 1 < length && typed[at] == word[at + 1] && typed[at + 1] == word[at] &&
            !memcmp(typed + at + 2, word + at + 2, length - at - 2))
            return LIKELY_SLIP;
    }
    if (length == typed_length + 1 && !memcmp(typed + at, word + at + 1, typed_length - at))
        return LIKELY_SLIP;
    if (typed_length == length + 1 && !memcmp(typed + at + 1, word + at, length - at)) {
        if ((at && (typed[at] == typed[at - 1] || adjacent(typed[at - 1], typed[at]))) ||
            (at + 1 < typed_length && adjacent(typed[at + 1], typed[at])))
            return LIKELY_SLIP;
        return UNLIKELY_SLIP;
    }
    return NO_EDIT;
}

static const uint8_t *word_bucket(unsigned letter) {
    const uint8_t *offset = studio_typo_words + 2U * letter;
    return studio_typo_words + 54U + ((unsigned)offset[0] | ((unsigned)offset[1] << 8));
}

// The header stores the shared prefix and suffix lengths in two nibbles.
// A suffix of 15 or more bytes uses an extra byte for the remainder.
static unsigned read_word(const uint8_t **cursor, char *word) {
    const uint8_t header = *(*cursor)++;
    const unsigned prefix = header >> 4;
    unsigned suffix = header & 15U;
    if (suffix == 15U)
        suffix += *(*cursor)++;
    memcpy(word + prefix, *cursor, suffix);
    *cursor += suffix;
    return prefix + suffix;
}

static float word_score(uint8_t prefix, uint8_t before, const char *word, unsigned length, bool (*current)(uint32_t),
                        uint32_t revision) {
    float next[MS_SYMBOLS], score = 0;
    // Replay the symbol before the word to get the first letter's scores.
    ms_truncate(prefix - 1);
    ms_step(before, next);
    for (unsigned i = 0; i < length; ++i) {
        if (!current(revision))
            return 0;
        const uint8_t symbol = MODEL_A + word[i] - 'a';
        score += next[symbol];
        ms_step(symbol, next);
    }
    return score + next[MODEL_SPACE];
}

uint8_t studio_typo_suggest(const uint8_t *input, uint8_t length, uint8_t word_length,
                            uint8_t replacement[STUDIO_TYPO_WORD_MAX], bool (*current)(uint32_t), uint32_t revision) {
    if (word_length < 2 || word_length > STUDIO_TYPO_WORD_MAX)
        return 0;

    const uint8_t start = length - word_length;
    const unsigned letter = input[start] - MODEL_A;
    const uint8_t *first = word_bucket(letter), *end = word_bucket(letter + 1);
    char typed[STUDIO_TYPO_WORD_MAX], word[STUDIO_TYPO_WORD_MAX] = {(char)('a' + letter)};
    for (unsigned i = 0; i < word_length; ++i)
        typed[i] = 'a' + input[start + i] - MODEL_A;

    bool has_candidate = false;
    for (const uint8_t *cursor = first; cursor < end && current(revision);) {
        const unsigned size = read_word(&cursor, word);
        if (size == word_length && !memcmp(typed, word, size))
            return 0;
        has_candidate |= classify(typed, word_length, word, size) != NO_EDIT;
    }
    if (!has_candidate || !current(revision))
        return 0;

    const uint8_t prefix = start + 1;
    const uint8_t before = start ? input[start - 1] : MODEL_BOS;
    float best = word_score(prefix, before, typed, word_length, current, revision) - 0.0100503f;
    float total = 1;
    uint8_t best_length = 0;
    word[0] = (char)('a' + letter);
    for (const uint8_t *cursor = first; cursor < end && current(revision);) {
        const unsigned size = read_word(&cursor, word);
        const edit_kind_t kind = classify(typed, word_length, word, size);
        if (kind == NO_EDIT)
            continue;
        const float score =
            word_score(prefix, before, word, size, current, revision) - (kind == LIKELY_SLIP ? 6.2265367f : 9.7330946f);
        if (score > best) {
            total = total * expf(best - score) + 1;
            best = score;
            best_length = size;
            for (unsigned i = 0; i < size; ++i)
                replacement[i] = MODEL_A + word[i] - 'a';
        } else {
            total += expf(score - best);
        }
    }
    ms_truncate(prefix);
    return current(revision) && total <= 1.0f / 0.9f ? best_length : 0;
}
