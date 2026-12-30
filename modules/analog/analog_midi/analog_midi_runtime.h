#ifndef ANALOG_MIDI_RUNTIME_H
#define ANALOG_MIDI_RUNTIME_H
#include <stdbool.h>
#include <stdint.h>

// Scanner task: calibrated depth 0..1000 and monotonic milliseconds.
void analog_midi_sample(uint8_t index, uint16_t depth, uint32_t now);
void analog_midi_end_scan(void);
// Keyboard task only.
bool analog_midi_process_key(uint8_t index, uint32_t key, bool pressed);
bool analog_midi_poll(void);
#endif
