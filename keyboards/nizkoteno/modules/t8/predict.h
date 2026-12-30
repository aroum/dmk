#ifndef NIZKOTENO_T8_PREDICT_H
#define NIZKOTENO_T8_PREDICT_H

#include <stddef.h>
#include <stdint.h>

enum { T8_GROUPS = 8, T8_WORD_MAX = 24, T8_ALPHABET = 32 };

void t8_predict(const uint8_t *groups, size_t length, const uint8_t *previous, const int8_t *neural, uint8_t *output);
uint8_t t8_group_leader(uint8_t group);

#endif
