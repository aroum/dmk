#include "s1_rank.h"

#include "s1_engine.h"

#include <string.h>

#include "nizkoteno_neural_weights.h"

enum { SPACE = 33, BOS = 34 };

static bool opened;
static uint8_t tokens[MS_CONTEXT];
static float next[MS_CONTEXT][MS_SYMBOLS];
static unsigned current_start, current_length;

void nizkoteno_neural_init(void) {
    opened = ms_open(nizkoteno_neural_weights);
}

bool nizkoteno_neural_prepare(const ModelInput *input, bool (*still_current)(void *), void *context) {
    if (!opened)
        return false;
    uint8_t requested[MS_CONTEXT] = {BOS};
    size_t previous = strlen((const char *)input->previous);
    size_t length = strlen((const char *)input->text);
    size_t prefix = 1;
    if (previous) {
        memcpy(requested + prefix, input->previous, previous);
        prefix += previous;
        requested[prefix++] = SPACE;
    }
    memcpy(requested + prefix, input->text, length);

    unsigned shared = 0;
    while (shared < ms_length() && shared < prefix + length && tokens[shared] == requested[shared])
        ++shared;
    ms_truncate((uint8_t)shared);
    for (unsigned i = shared; i < prefix + length; ++i) {
        if (still_current && !still_current(context))
            return false;
        tokens[i] = requested[i];
        ms_step(tokens[i], next[i]);
    }
    current_start = prefix;
    current_length = length;
    return true;
}

int nizkoteno_neural_completion(uint8_t letter) {
    float score = 20 + 4 * next[current_start + current_length - 1][letter];
    return score > 0 ? (int)score : 0;
}

int nizkoteno_neural_correction(const uint8_t *typed, const uint8_t *candidate, unsigned candidate_length) {
    unsigned shared = 0;
    while (shared < candidate_length && shared < current_length && candidate[shared] == typed[shared])
        ++shared;
    unsigned before = shared < current_length ? typed[shared] : SPACE;
    unsigned after = shared < candidate_length ? candidate[shared] : SPACE;
    const float *prediction = next[current_start + shared - 1];
    float difference = 4 * (prediction[after] - prediction[before]);
    return difference > 12 ? 12 : difference < -12 ? -12 : (int)difference;
}

#ifdef NIZKOTENO_S1_FULL_COMPLETION
bool nizkoteno_neural_score_suffix(const uint8_t *suffix, unsigned length, float *score, bool (*still_current)(void *),
                                   void *context) {
    unsigned prefix = current_start + current_length;
    unsigned shared = 0;
    while (shared < length && prefix + shared < ms_length() && tokens[prefix + shared] == suffix[shared])
        ++shared;
    ms_truncate((uint8_t)(prefix + shared));

    float total = 0;
    for (unsigned i = 0; i < length; ++i) {
        if (still_current && !still_current(context))
            return false;
        unsigned position = prefix + i;
        total += next[position - 1][suffix[i]];
        if (i >= shared) {
            tokens[position] = suffix[i];
            ms_step(suffix[i], next[position]);
        }
    }
    // Include the word boundary and normalize by length so a short suffix
    // does not win simply because it has fewer factors in its probability.
    *score = (total + next[prefix + length - 1][SPACE]) / (length + 1);
    return true;
}

void nizkoteno_neural_finish_scoring(void) {
    ms_truncate((uint8_t)(current_start + current_length));
}
#endif
