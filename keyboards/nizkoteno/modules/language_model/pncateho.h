#ifndef NIZKOTENO_PNCATEHO_H
#define NIZKOTENO_PNCATEHO_H

enum { BASE, SYM, NUM, NAV, MATH, RGB };
enum { POS_B, POS_F, POS_T, POS_J, POS_H, POS_C, POS_N, POS_Y, POS_X, POS_S };

enum {
    PNCATEHO_CHORD_COUNT = 0
#define CHORD(name, layer, first, second, key, mods) +1
#include "pncateho_chords.def"
#undef CHORD
};
#define CHORDS_COUNT PNCATEHO_CHORD_COUNT
// DMK uses zero for layer fall-through. QMK KC_NO blocks fall-through.
#define PNCATEHO_DISABLED MK(0, K_NULL)

#ifdef DEFINE_KEYMAP
#ifdef NIZKOTENO_LANGUAGE_MODEL
void nizkoteno_chord_tap(uint8_t key, uint8_t mods);
#else
void keyboard_send_key(uint16_t keycode, bool pressed);
void usb_process_key_with_modifiers(uint8_t mods, uint8_t key, bool pressed);

static void nizkoteno_chord_tap(uint8_t key, uint8_t mods) {
    if (!key)
        return;
    if (mods) {
        usb_process_key_with_modifiers(mods, key, true);
        usb_process_key_with_modifiers(mods, key, false);
    } else {
        keyboard_send_key(key, true);
        keyboard_send_key(key, false);
    }
}
#endif
#define CHORD(name, layer, first, second, key, mods)                                                                   \
    static void chord_##layer##_##name(void) {                                                                         \
        nizkoteno_chord_tap(key, mods);                                                                                \
    }
#include "pncateho_chords.def"
#undef CHORD

const Chord my_chords[] = {
#define CHORD(name, layer, first, second, key, mods)                                                                   \
    {.keys = {K(0, POS_##first, layer), K(0, POS_##second, layer)}, .key_count = 2, .action = chord_##layer##_##name},
#include "pncateho_chords.def"
#undef CHORD
};

// Column order matches QMK's LAYOUT(B,F,T,J,H,C,N,Y,X,S).
#define SPACE_SHIFT HT(MOD_LSHIFT, K_SPC)
const uint32_t keymap[][NUM_KEYS] = {
#ifdef NIZKOTENO_PNCATEHO
    [BASE] = {HT(MO(NUM), K_B), K_F, K_T, HT(MO(SYM), K_J), HT(MO(MATH), K_H), K_C, K_N, HT(MO(RGB), K_Y),
              HT(MO(NAV), K_BSPC), SPACE_SHIFT},
    [SYM] = {K_SLSH, MK(MOD_LSHIFT, K_7), MK(MOD_LSHIFT, K_1), PNCATEHO_DISABLED,
             MK(MOD_LSHIFT, K_2), MK(MOD_LSHIFT, K_6), MK(MOD_LSHIFT, K_4), K_BKSL, K_BSPC, SPACE_SHIFT},
    [RGB] = {RGB_VAI, RGB_HUI, RGB_NEXT, RGB_NEXT, RGB_VAD, RGB_HUD, RGB_PREV,
             PNCATEHO_DISABLED, K_BSPC, SPACE_SHIFT},
    [NUM] = {PNCATEHO_DISABLED, K_4, K_5, K_6, K_EQL, K_1, K_2, K_3, K_PDOT, SPACE_SHIFT},
#else
    [BASE] = {K_B, K_F, K_T, K_J, K_H, K_C, K_N, K_Y, SPACE_SHIFT, HT(MO(SYM), K_BSPC)},
    [SYM] = {K_1, K_2, PNCATEHO_DISABLED, PNCATEHO_DISABLED, K_7, K_MINS, MK(MOD_LSHIFT, K_SLSH), K_SLSH,
             OS_LAYER(NUM), K_TRNS},
    [NUM] = {K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0},
#endif
    [NAV] = {K_LEFT, K_DOWN, K_UP, K_RIGHT, OS_GUI, OS_ALT, OS_CTRL, K_ESC,
             PNCATEHO_DISABLED, SPACE_SHIFT},
    [MATH] = {K_NUMLOCK, MK(MOD_LSHIFT, K_8), MK(MOD_LSHIFT, K_9), MK(MOD_LSHIFT, K_EQL),
              K_RSFT, K_PSLS, MK(MOD_LSHIFT, K_0), K_MINS, K_BSPC, SPACE_SHIFT},
};
#undef SPACE_SHIFT

const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
const Macro keyboard_macros[] = {};
const uint8_t keyboard_macros_count = 0;
#endif
#endif
