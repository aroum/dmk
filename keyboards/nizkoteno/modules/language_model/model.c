#include "model.h"
#include "ytsuken.h"
#ifdef NIZKOTENO_NEURAL_MODEL
#include "s1_rank.h"
#endif

#include <string.h>

#include "nizkoteno_model_data.h"

uint8_t nizkoteno_hid(uint8_t letter) {
    return letter < sizeof(nizkoteno_ytsuken_hid) ? nizkoteno_ytsuken_hid[letter] : 0;
}

uint8_t nizkoteno_letter(uint8_t hid) {
    if (hid == 53) // Grave position is ё in ЙЦУКЕН.
        return 6;
    for (unsigned i = 1; i < sizeof(nizkoteno_ytsuken_hid); ++i)
        if (nizkoteno_ytsuken_hid[i] == hid)
            return i;
    return 0;
}

static const uint8_t *word(unsigned index) {
    return word_data + word_offsets[index];
}

static unsigned lower_bound(const uint8_t *text, size_t length) {
    unsigned first = 0, last = WORD_COUNT;
    while (first < last) {
        unsigned mid = (first + last) / 2;
        const uint8_t *candidate = word(mid);
        size_t common = candidate[0] < length ? candidate[0] : length;
        int order = memcmp(candidate + 2, text, common);
        if (order < 0 || (order == 0 && candidate[0] < length))
            first = mid + 1;
        else
            last = mid;
    }
    return first;
}

static unsigned lower_bound_bigram(bigram_key_t key) {
    unsigned lo = 0, hi = BIGRAM_COUNT;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (bigram_keys[mid] < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static int bigram(unsigned previous, unsigned current) {
    unsigned bigram_count = BIGRAM_COUNT;
    if (previous == WORD_COUNT || bigram_count == 0)
        return 0;
    bigram_key_t key = ((bigram_key_t)previous << BIGRAM_ID_BITS) | current;
    unsigned index = lower_bound_bigram(key);
    return index < bigram_count && bigram_keys[index] == key ? bigram_weights[index] : 0;
}

static int completion_score(const uint8_t *candidate, unsigned len, int boost, bool neural) {
    int score = candidate[1] + boost - (candidate[0] - (int)len);
#ifdef NIZKOTENO_NEURAL_MODEL
    if (neural)
        score += nizkoteno_neural_completion(candidate[2 + len]);
#else
    (void)neural;
#endif
    return score;
}

static void rank_two_letters(unsigned id, int boost, bool neural, unsigned *winner, int *best) {
    const uint8_t *candidate = word(id);
    if (candidate[0] <= 2)
        return;
    int score = completion_score(candidate, 2, boost, neural);
    if (score > *best || (score == *best && *winner < WORD_COUNT && id < *winner)) {
        *best = score;
        *winner = id;
    }
}

static void complete_two_letters(const uint8_t *text, unsigned start, unsigned previous, uint8_t *output, bool neural) {
    unsigned prefix = (text[0] - 1u) * 32u + text[1] - 1u;
    unsigned winner = WORD_COUNT;
    int best = -1;
    if (!neural && prefix_best[prefix]) {
        unsigned id = prefix_best[prefix] - 1;
        rank_two_letters(id, bigram(previous, id), neural, &winner, &best);
    }
#ifdef NIZKOTENO_NEURAL_MODEL
    if (neural) {
        // The neural model gives words sharing a next letter the same bonus.
        // For each next letter only the best unboosted word can win.
        for (unsigned i = 0; i < 32; ++i) {
            unsigned entry = prefix_next_best[prefix * 32 + i];
            if (entry)
                rank_two_letters(entry - 1, bigram(previous, entry - 1), neural, &winner, &best);
        }
    }
#endif

    unsigned bigram_count = BIGRAM_COUNT;
    if (previous < WORD_COUNT && bigram_count > 0) {
        uint8_t next[] = {(prefix + 1) / 32 + 1, (prefix + 1) % 32 + 1};
        unsigned end = lower_bound(next, sizeof(next));
        bigram_key_t high = (bigram_key_t)previous << BIGRAM_ID_BITS;
        // Only candidates with a bigram for this context can improve the
        // unboosted scores already represented by the prefix index.
        for (unsigned i = lower_bound_bigram(high | start); i < bigram_count && bigram_keys[i] < (high | end); ++i) {
            unsigned id = (unsigned)(bigram_keys[i] & (((bigram_key_t)1 << BIGRAM_ID_BITS) - 1));
            rank_two_letters(id, bigram_weights[i], neural, &winner, &best);
        }
    }
    if (winner < WORD_COUNT)
        memcpy(output, word(winner) + 2, word(winner)[0]);
}

// A collision can only preserve the typed word. Full strings are needed only
// for the words eligible as completion or correction candidates.
static bool known_spelling(const uint8_t *text) {
    unsigned known_hash_count = KNOWN_HASH_COUNT;
    if (known_hash_count == 0)
        return false;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; text[i]; ++i)
        hash = (hash ^ text[i]) * 16777619u;
    unsigned lo = 0, hi = known_hash_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (known_hashes[mid] < hash)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < known_hash_count && known_hashes[lo] == hash;
}

// PNCATEHO base chord masks, indexed by HID usage.
static const uint16_t chord_masks[56] = {
    [5] = 1u << 0,  [9] = 1u << 1, [23] = 1u << 2, [13] = 1u << 3, [11] = 1u << 4, [6] = 1u << 5, [17] = 1u << 6,
    [28] = 1u << 7, [7] = 9,       [14] = 144,     [21] = 48,      [25] = 192,     [15] = 3,      [10] = 12,
    [8] = 96,       [29] = 6,      [22] = 80,      [16] = 160,     [24] = 5,       [19] = 10,     [54] = 129,
    [27] = 24,      [20] = 65,     [47] = 40,      [51] = 20,      [12] = 130,     [55] = 33,     [26] = 72,
    [18] = 66,      [52] = 36,     [4] = 132,      [48] = 18,
};

static int edit_cost(const uint8_t *a, unsigned na, const uint8_t *b, unsigned nb) {
    unsigned i = 0;
    while (i < na && i < nb && a[i] == b[i])
        ++i;
    if (na == nb) {
        if (i == na)
            return 0;
        if (!memcmp(a + i + 1, b + i + 1, na - i - 1)) {
            unsigned delta = chord_masks[nizkoteno_hid(a[i])] ^ chord_masks[nizkoteno_hid(b[i])];
            return delta && !(delta & (delta - 1)) ? 1 : 3;
        }
        if (i + 1 < na && a[i] == b[i + 1] && a[i + 1] == b[i] && !memcmp(a + i + 2, b + i + 2, na - i - 2))
            return 2;
    } else if (na + 1 == nb && !memcmp(a + i, b + i + 1, na - i)) {
        return 2;
    } else if (nb + 1 == na && !memcmp(a + i + 1, b + i, nb - i)) {
        return 2;
    }
    return 0;
}

typedef struct {
    const uint8_t *word;
    int best;
    int runner_up;
#ifdef NIZKOTENO_NEURAL_MODEL
    bool neural;
#endif
} Correction;

static void rank_correction(Correction *rank, const uint8_t *text, size_t len, unsigned previous, unsigned id) {
    const uint8_t *candidate = word(id);
    unsigned size = candidate[0];
    if (size + 1 < len || size > len + 1)
        return;
    int cost = edit_cost(text, len, candidate + 2, size);
    if (!cost)
        return;
    int score = candidate[1] + bigram(previous, id) - 18 * cost;
#ifdef NIZKOTENO_NEURAL_MODEL
    if (rank->neural)
        score += nizkoteno_neural_correction(text, candidate + 2, size);
#endif
    if (score > rank->best) {
        rank->runner_up = rank->best;
        rank->best = score;
        rank->word = candidate;
    } else if (score > rank->runner_up) {
        rank->runner_up = score;
    }
}

static void correct_word(const uint8_t *text, size_t len, unsigned previous, uint8_t *output, bool neural) {
    Correction rank = {.best = 44};
#ifdef NIZKOTENO_NEURAL_MODEL
    rank.neural = neural;
#else
    (void)neural;
#endif

    // One insertion, deletion or substitution preserves at least one of
    // these two-letter anchors. A transposition can cross both only at len 4.
    for (unsigned id = lower_bound(text, 2); id < WORD_COUNT; ++id) {
        const uint8_t *candidate = word(id);
        if (candidate[0] < 2 || candidate[2] != text[0] || candidate[3] != text[1])
            break;
        rank_correction(&rank, text, len, previous, id);
    }
    unsigned suffix = (text[len - 2] - 1u) * 32u + text[len - 1] - 1u;
    for (unsigned slot = suffix_starts[suffix]; slot < suffix_starts[suffix + 1]; ++slot) {
        unsigned id = suffix_order[slot];
        const uint8_t *candidate = word(id);
        if (candidate[2] != text[0] || candidate[3] != text[1])
            rank_correction(&rank, text, len, previous, id);
    }
    if (len == 4 && text[1] != text[2]) {
        uint8_t swapped[] = {text[0], text[2], text[1], text[3]};
        unsigned id = lower_bound(swapped, sizeof(swapped));
        if (id < WORD_COUNT && word(id)[0] == sizeof(swapped) && !memcmp(word(id) + 2, swapped, sizeof(swapped)))
            rank_correction(&rank, text, len, previous, id);
    }
    if (rank.word && rank.best - rank.runner_up >= 8)
        memcpy(output, rank.word + 2, rank.word[0]);
}

typedef struct {
    unsigned id;
    unsigned len;
    const uint8_t *text;
    bigram_key_t key;
    unsigned bigram_index;
} Completions;

static Completions completion_range(const uint8_t *text, unsigned len, unsigned index, unsigned previous) {
    bigram_key_t key = ((bigram_key_t)previous << BIGRAM_ID_BITS) | index;
    return (Completions){.id = index,
                         .len = len,
                         .text = text,
                         .key = key,
                         .bigram_index = previous < WORD_COUNT ? lower_bound_bigram(key) : BIGRAM_COUNT};
}

static const uint8_t *next_completion(Completions *range, int *boost) {
    while (range->id < WORD_COUNT) {
        const uint8_t *candidate = word(range->id++);
        if (candidate[0] < range->len || memcmp(candidate + 2, range->text, range->len))
            break;
        // Word IDs and bigram keys are sorted, so one search locates
        // the first context match for the entire prefix range.
        *boost = 0;
        unsigned bigram_count = BIGRAM_COUNT;
        if (range->bigram_index < bigram_count && bigram_keys[range->bigram_index] == range->key)
            *boost = bigram_weights[range->bigram_index++];
        ++range->key;
        if (candidate[0] != range->len)
            return candidate;
    }
    return NULL;
}

static unsigned exact_word_id(const uint8_t *text, size_t length) {
    if (!length)
        return WORD_COUNT;
    unsigned id = lower_bound(text, length);
    return id < WORD_COUNT && word(id)[0] == length && !memcmp(word(id) + 2, text, length) ? id : WORD_COUNT;
}

#ifdef NIZKOTENO_S1_FULL_COMPLETION
enum { FULL_COMPLETION_CANDIDATES = 3, FULL_COMPLETION_WEIGHT = 10 };

typedef struct {
    const uint8_t *word;
    int shortlist_score;
    int prior;
} CompletionCandidate;

bool nizkoteno_rerank_completion(const ModelInput *input, ModelOutput *output, bool (*still_current)(void *),
                                 void *context) {
    size_t len = strlen((const char *)input->text);
    if (!input->complete || !output->completion[0])
        return false;
    unsigned start = lower_bound(input->text, len);
    unsigned previous = exact_word_id(input->previous, strlen((const char *)input->previous));
    Completions range = completion_range(input->text, len, start, previous);
    CompletionCandidate shortlist[FULL_COMPLETION_CANDIDATES] = {0};
    unsigned count = 0;
    const uint8_t *candidate;
    int boost;
    while ((candidate = next_completion(&range, &boost))) {
        int prior = completion_score(candidate, len, boost, false);
        int score = prior + nizkoteno_neural_completion(candidate[2 + len]);
        if (score <= -1)
            continue;
        unsigned i = count;
        while (i > 0 && score > shortlist[i - 1].shortlist_score)
            --i;
        if (i == FULL_COMPLETION_CANDIDATES)
            continue;
        if (count < FULL_COMPLETION_CANDIDATES)
            ++count;
        for (unsigned j = count - 1; j > i; --j)
            shortlist[j] = shortlist[j - 1];
        shortlist[i] = (CompletionCandidate){.word = candidate, .shortlist_score = score, .prior = prior};
    }
    if (count < 2)
        return false;

    const uint8_t *winner = NULL;
    float best = 0;
    for (unsigned i = 0; i < count; ++i) {
        candidate = shortlist[i].word;
        float likelihood;
        if (!nizkoteno_neural_score_suffix(candidate + 2 + len, candidate[0] - len, &likelihood, still_current,
                                           context)) {
            nizkoteno_neural_finish_scoring();
            return false;
        }
        float score = shortlist[i].prior + FULL_COMPLETION_WEIGHT * likelihood;
        if (!winner || score > best) {
            winner = candidate;
            best = score;
        }
    }
    nizkoteno_neural_finish_scoring();
    memcpy(output->completion, winner + 2, winner[0]);
    output->completion[winner[0]] = 0;
    return true;
}
#endif

static void predict(const ModelInput *input, ModelOutput *output, ModelTiming *timing, uint32_t (*clock_us)(void),
                    uint32_t started, bool neural) {
    *output = (ModelOutput){0};
    size_t len = strlen((const char *)input->text);
    if (len < 2)
        return;

    unsigned index = lower_bound(input->text, len);
    bool known = index < WORD_COUNT && word(index)[0] == len && !memcmp(word(index) + 2, input->text, len);
    unsigned previous = exact_word_id(input->previous, strlen((const char *)input->previous));

    uint32_t prepared = timing ? clock_us() : 0;
    if (input->complete && len == 2) {
        complete_two_letters(input->text, index, previous, output->completion, neural);
    } else if (input->complete) {
        int best = -1;
        Completions range = completion_range(input->text, len, index, previous);
        const uint8_t *candidate;
        int boost;
        while ((candidate = next_completion(&range, &boost))) {
            int score = completion_score(candidate, len, boost, neural);
            if (score > best) {
                best = score;
                memcpy(output->completion, candidate + 2, candidate[0]);
                output->completion[candidate[0]] = 0;
            }
        }
    }

    uint32_t completed = timing ? clock_us() : 0;
    if (input->correct && !known && len >= 4 && !known_spelling(input->text))
        correct_word(input->text, len, previous, output->correction, neural);
    if (timing) {
        timing->complete_us = completed - started;
        timing->correct_us = (prepared - started) + (clock_us() - completed);
    }
}

void nizkoteno_predict_timed(const ModelInput *input, ModelOutput *output, ModelTiming *timing,
                             uint32_t (*clock_us)(void)) {
    predict(input, output, timing, clock_us, timing ? clock_us() : 0, false);
}

#ifdef NIZKOTENO_NEURAL_MODEL
bool nizkoteno_predict_neural(const ModelInput *input, ModelOutput *output, ModelTiming *timing,
                              uint32_t (*clock_us)(void), bool (*still_current)(void *), void *context) {
    uint32_t started = timing ? clock_us() : 0;
    if (!nizkoteno_neural_prepare(input, still_current, context))
        return false;
    predict(input, output, timing, clock_us, started, true);
    return true;
}
#endif

void nizkoteno_predict(const ModelInput *input, ModelOutput *output) {
    nizkoteno_predict_timed(input, output, NULL, NULL);
}
