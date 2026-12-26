#ifndef NIZKOTENO_MODEL_H
#define NIZKOTENO_MODEL_H

#include <stdbool.h>
#include <stdint.h>

enum { MODEL_WORD_MAX = 24 };

typedef struct {
    uint8_t text[MODEL_WORD_MAX + 1];
    uint8_t previous[MODEL_WORD_MAX + 1];
    bool complete;
    bool correct;
} ModelInput;

typedef struct {
    uint8_t completion[MODEL_WORD_MAX + 1];
    uint8_t correction[MODEL_WORD_MAX + 1];
} ModelOutput;

typedef struct {
    uint32_t complete_us;
    uint32_t correct_us;
} ModelTiming;

void nizkoteno_predict_timed(const ModelInput *input, ModelOutput *output, ModelTiming *timing,
                             uint32_t (*clock_us)(void));
void nizkoteno_predict(const ModelInput *input, ModelOutput *output);
#ifdef NIZKOTENO_NEURAL_MODEL
bool nizkoteno_predict_neural(const ModelInput *input, ModelOutput *output, ModelTiming *timing,
                              uint32_t (*clock_us)(void), bool (*still_current)(void *), void *context);
#endif
#ifdef NIZKOTENO_S1_FULL_COMPLETION
// Called after a successful nizkoteno_predict_neural for the same input.
bool nizkoteno_rerank_completion(const ModelInput *input, ModelOutput *output, bool (*still_current)(void *),
                                 void *context);
#endif
uint8_t nizkoteno_letter(uint8_t hid);
uint8_t nizkoteno_hid(uint8_t letter);

#endif
