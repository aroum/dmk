#ifndef STUDIO_TYPO_H
#define STUDIO_TYPO_H

#include <stdbool.h>
#include <stdint.h>

enum { STUDIO_TYPO_WORD_MAX = 20, MODEL_BOS = 1, MODEL_SPACE = 9, MODEL_A = 17 };

// The model already contains BOS and the input. Keep its prefix before the
// current word intact and return the winning replacement as model symbols.
uint8_t studio_typo_suggest(const uint8_t *input, uint8_t length, uint8_t word_length,
                            uint8_t replacement[STUDIO_TYPO_WORD_MAX], bool (*current)(uint32_t), uint32_t revision);

#endif
