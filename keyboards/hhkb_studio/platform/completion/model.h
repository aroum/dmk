// The student model in firmware: reads one symbol at a time and scores the next one.
//
// It runs the packed model that makes_sense/student/export.py writes, in place, from flash: a Llama-shaped
// character model with 8-bit weights. Working values are floats (the keyboard's chip has a float unit); what
// earlier symbols leave for later ones (keys and values) is kept as 16-bit numbers with one scale each, which
// halves the memory a float cache would take.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MS_SYMBOLS 43  // makes_sense/student/symbols.py
#define MS_CONTEXT 64  // symbols the model can hold at once

// Point the engine at a packed model and forget any text. False if this build cannot run it.
bool ms_open(const uint8_t *packed);

// How many symbols the model holds now.
uint8_t ms_length(void);

// Forget everything after the first `length` symbols (to undo a look-ahead, or to start again at 0).
void ms_truncate(uint8_t length);

// Read one more symbol (the caller keeps ms_length() below MS_CONTEXT) and write the log-probability of each
// possible next symbol into `next`.
void ms_step(uint8_t symbol, float next[MS_SYMBOLS]);

#ifdef MS_SCOPE
// A build that draws the model (the web page) defines MS_SCOPE and this, which ms_step calls for every head of every
// layer as it reads the symbol at position count - 1: the head's weight on each position 0 to count - 1, before they
// are divided by their sum. The firmware never defines it.
void ms_scope_looked(uint8_t layer, uint8_t head, const float *weights, uint8_t count);
#endif
