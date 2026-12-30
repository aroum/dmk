#ifndef NIZKOTENO_S1_RANK_H
#define NIZKOTENO_S1_RANK_H

#include "model.h"

void nizkoteno_neural_init(void);
bool nizkoteno_neural_prepare(const ModelInput *input, bool (*still_current)(void *), void *context);
int nizkoteno_neural_completion(uint8_t letter);
int nizkoteno_neural_correction(const uint8_t *typed, const uint8_t *candidate, unsigned candidate_length);

#ifdef NIZKOTENO_S1_FULL_COMPLETION
bool nizkoteno_neural_score_suffix(const uint8_t *suffix, unsigned length, float *score, bool (*still_current)(void *),
                                   void *context);
void nizkoteno_neural_finish_scoring(void);
#endif

#endif
