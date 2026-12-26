#ifndef NIZKOTENO_T8_KEYMAP_H
#define NIZKOTENO_T8_KEYMAP_H

#define CHORDS_COUNT 1

#ifdef DEFINE_KEYMAP
enum { T8_BASE, T8_NAV };
#define T8_FN1 HT(MO(T8_NAV), K_BSPC)
#define T8_FN2 HT(MOD_LSHIFT, K_SPC)

void nizkoteno_t8_tab(void);

const Chord my_chords[] = {
    {.keys = {K(0, 8, T8_BASE), K(0, 9, T8_BASE)}, .key_count = 2, .action = nizkoteno_t8_tab},
};

// On ЙЦУКЕН the eight base HID usages stand for И А Е О / Р С Т Н.
const uint32_t keymap[][NUM_KEYS] = {
    [T8_BASE] = {K_B, K_F, K_T, K_J, K_H, K_C, K_N, K_Y, T8_FN1, T8_FN2},
    [T8_NAV] = {K_LEFT, K_DOWN, K_UP, K_RIGHT, OS_GUI, OS_ALT, OS_CTRL, K_ESC, T8_FN1, T8_FN2},
};

#undef T8_FN1
#undef T8_FN2

const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
const Macro keyboard_macros[] = {};
const uint8_t keyboard_macros_count = 0;
#endif

#endif
