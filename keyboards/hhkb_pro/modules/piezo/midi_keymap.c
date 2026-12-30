#include "config.h"
#include "keys.h"
#include "vial.h"

extern const uint32_t keymap[][NUM_KEYS];

uint32_t keyboard_keymap_lookup(uint8_t layer, unsigned index) {
    // Keep the shortcut available even if VIA loaded the pre-MIDI Fn layout.
    if (index == HHKB_SPACE_INDEX && (layer == HHKB || layer == HHKB_2))
        return layer == HHKB ? DF(BASE_2) : DF(BASE);

    if (layer == BASE_2 || layer == HHKB_2) {
        for (unsigned i = 0; i < NUM_KEYS; ++i) {
            uint32_t key = dynamic_keymap[BASE_2][i];
            if (key >= MIDI_NOTE_C_0 && key <= MIDI_NOTE_B_5)
                return dynamic_keymap[layer][index];
        }
        // Older saved layers 2/3 may still contain a second typing layout.
        return keymap[layer][index];
    }
    return dynamic_keymap[layer][index];
}
