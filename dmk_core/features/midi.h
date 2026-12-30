#ifndef MIDI_H
#define MIDI_H

#include "config.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if (defined(MIDI_USB) || defined(MIDI_ENABLE) || defined(MIDI_JACK)) && !defined(NO_MIDI)

/**
 * @brief Initialize MIDI subsystem state and hardware interfaces.
 */
void dmk_midi_init(void);
uint8_t dmk_midi_channel(void);
void dmk_midi_analog_cc(uint8_t channel, uint8_t cc, uint8_t value);
void dmk_midi_analog_pitchbend(uint8_t channel, int16_t value);
bool dmk_midi_process_keycode_velocity(uint32_t key, bool pressed, uint8_t velocity);

/**
 * @brief Process a MIDI keycode.
 * @param key 32-bit keycode
 * @param pressed True on press, false on release
 * @return true if keycode is a MIDI action and was handled, false otherwise
 */
bool dmk_midi_process_keycode(uint32_t key, bool pressed);

#ifdef DMK_MIDI_MATRIX_NOTE_HOLDS
// Balance physical keys that share a note, including keys resolved on different layers.
bool dmk_midi_process_matrix_keycode(uint32_t key, bool pressed);
#endif

#else

static inline void dmk_midi_init(void) {}
static inline bool dmk_midi_process_keycode(uint32_t key, bool pressed) {
    (void)key;
    (void)pressed;
    return false;
}
#endif // defined(MIDI_USB) || defined(MIDI_ENABLE) || defined(MIDI_JACK)

#if !defined(DMK_MIDI_MATRIX_NOTE_HOLDS) || defined(NO_MIDI) || \
    !(defined(MIDI_USB) || defined(MIDI_ENABLE) || defined(MIDI_JACK))
static inline bool dmk_midi_process_matrix_keycode(uint32_t key, bool pressed) {
    return dmk_midi_process_keycode(key, pressed);
}
#endif

#ifdef __cplusplus
}
#endif

#endif // MIDI_H
