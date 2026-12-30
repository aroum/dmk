#ifndef DMK_PIEZO_H
#define DMK_PIEZO_H

#include <stdint.h>

#define DMK_PIEZO_SILENT UINT8_MAX

// Reissue feedback for the current note after a change such as a layer switch.
void dmk_piezo_refresh_feedback(void);

// Optional board callback. Called in task context, with serialized MIDI updates.
void dmk_piezo_note_feedback(uint8_t note, uint8_t velocity);

#endif
