#ifndef NIZKOTENO_PIEZO_KEYMAP_H
#define NIZKOTENO_PIEZO_KEYMAP_H

enum { PIEZO_BASE, PIEZO_LOWER, PIEZO_UPPER };

#ifdef DEFINE_KEYMAP
#define PIEZO_SCALE(N, U) \
    MIDI_NOTE_C_##N, MIDI_NOTE_D_##N, MIDI_NOTE_E_##N, MIDI_NOTE_F_##N, \
    MIDI_NOTE_G_##N, MIDI_NOTE_A_##N, MIDI_NOTE_B_##N, MIDI_NOTE_C_##U

const uint32_t keymap[][NUM_KEYS] = {
    [PIEZO_BASE] = {PIEZO_SCALE(3, 4), MO(PIEZO_LOWER), MO(PIEZO_UPPER)},
    [PIEZO_LOWER] = {PIEZO_SCALE(2, 3), K_TRNS, K_TRNS},
    [PIEZO_UPPER] = {PIEZO_SCALE(4, 5), K_TRNS, K_TRNS},
};

const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
const Macro keyboard_macros[] = {};
const uint8_t keyboard_macros_count = 0;
#undef PIEZO_SCALE
#endif

#endif
