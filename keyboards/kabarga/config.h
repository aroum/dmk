#ifndef CONFIG_H
#define CONFIG_H

// Uncomment to build for Kabarga Mini (5 columns, 36 keys), or pass -d MINI
// #define MINI

#define VIAL_KEYBOARD_NAME "Kabarga"
#ifndef VIAL
#define VIAL
#endif

#ifdef MINI
#define VIA_FIXED_LAYOUT_OPTIONS 1U
#else
#define VIA_FIXED_LAYOUT_OPTIONS 0U
#endif

#include "pin_defs.h"

#define DEFAULT_MCU nrf52840
#define TAPPING_TERM_DEFAULT 220
#define PERMISSIVE_HOLD 1
#define HOLD_TAP_TAP_PREFERRED 0
#define QUICK_TAP_TERM 150

/* --- Matrix Settings --- */
// Connection types: ROW2COL, COL2ROW, DIRECT
#define MATRIX_TYPE COL2ROW

// Pins for rows and columns (ProMicro pinout)
#ifdef MINI
#define ROW_PINS {PM_0, PM_2, PM_3, PM_21, PM_20, PM_18, PM_19}
#elif defined(CE)
#define ROW_PINS {PM_0, PM_3, PM_2, PM_21, PM_20, PM_19, PM_18}
#else
#define ROW_PINS {PM_21, PM_20, PM_19, PM_1, PM_0, PM_2, PM_3}
#endif
#define COL_PINS {PM_9, PM_8, PM_7, PM_6, PM_5, PM_4}

/* Power-only USB supplies do not send suspend; turn lights off without a host. */
#define USB_NO_HOST_SUSPEND_MS 3000

#ifdef CE
#if defined(MCU_nrf52840)
// nice!nano v2 external 3.3 V rail, shared by board peripherals.
#define NRF_EXTERNAL_VCC_ENABLE_PIN PM_VCC
#endif

/* --- RGB Backlight (Kabarga CE on Pro Micro D1 pin) --- */
#define RGB_PIN PM_1
#ifndef RGB_NUM
#define RGB_NUM 42
#endif
#ifndef RGB_LIMIT_VAL
#define RGB_LIMIT_VAL 60 // Max brightness limit = 60
#endif

// clang-format off
// Mapping from logical LAYOUT key index to physical daisy-chained LED index (0-based)
// Row 0: 6-1 (left) ; 42-37 (right) -> LEDs 5..0, 41..36
// Row 1: 7-12 (left); 31-36 (right) -> LEDs 6..11, 30..35
// Row 2: 18-13 (left); 30-25 (right) -> LEDs 17..12, 29..24
// Thumbs: 19-24 -> LEDs 18..23
#define RGB_MAP { \
     5,  4,  3,  2,  1,  0,   41, 40, 39, 38, 37, 36, \
     6,  7,  8,  9, 10, 11,   30, 31, 32, 33, 34, 35, \
    17, 16, 15, 14, 13, 12,   29, 28, 27, 26, 25, 24, \
                    18, 19, 20,   21, 22, 23 \
}

// Default Russian flag theme:
// Row 0: White (0xFFFFFF)
// Row 1: Blue  (0x0000FF)
// Row 2: Red   (0xFF0000)
// Thumbs: Red  (0xFF0000)
#define RGB_THEME_DEFAULT { \
    0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF,  0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, \
    0x0000FF, 0x0000FF, 0x0000FF, 0x0000FF, 0x0000FF, 0x0000FF,  0x0000FF, 0x0000FF, 0x0000FF, 0x0000FF, 0x0000FF, 0x0000FF, \
    0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000,  0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000, \
                                  0xFF0000, 0xFF0000, 0xFF0000,  0xFF0000, 0xFF0000, 0xFF0000 \
}
#define RGB_THEMES { RGB_THEME_DEFAULT }
#define RGB_DEFAULT_MODE 100 // Default to Theme Mode (Mode 100)
// clang-format on
#endif

/* --- Keymap Matrix --- */
#define NUM_ROWS 7
#define NUM_COLS 6
#ifdef MINI
#define NUM_KEYS 36

// Mini omits column 5 (PM_4) on both halves: C0..C4 on left and right.
// vial.json hides 0,0..2,0 on the left half for 5-Column (Mini), so shift
// left-half matrix tester columns 0..4 -> 1..5 to match Vial/DIA Matrix Tester.
#define VIA_MATRIX_STATE_COL(row, col) ((row) < 3 ? (uint8_t)((col) + 1) : (col))
#define VIA_KEYMAP_COL(row, col) ((row) < 3 ? ((col) > 0 ? (uint8_t)((col) - 1) : NUM_COLS) : (col))

// {ROW, COL} coordinate mapping (defines flat key index order)
// clang-format off
#define LAYOUT { \
    {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {3, 0}, {3, 1}, {3, 2}, {3, 3}, {3, 4}, \
    {1, 0}, {1, 1}, {1, 2}, {1, 3}, {1, 4}, {4, 0}, {4, 1}, {4, 2}, {4, 3}, {4, 4}, \
    {2, 0}, {2, 1}, {2, 2}, {2, 3}, {2, 4}, {5, 0}, {5, 1}, {5, 2}, {5, 3}, {5, 4}, \
                    {6, 3}, {6, 4}, {6, 5}, {6, 0}, {6, 1}, {6, 2} \
}
// clang-format on
#else
#define NUM_KEYS 42

// {ROW, COL} coordinate mapping (defines flat key index order)
// clang-format off
#define LAYOUT { \
    {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {3, 0}, {3, 1}, {3, 2}, {3, 3}, {3, 4}, {3, 5}, \
    {1, 0}, {1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {4, 0}, {4, 1}, {4, 2}, {4, 3}, {4, 4}, {4, 5}, \
    {2, 0}, {2, 1}, {2, 2}, {2, 3}, {2, 4}, {2, 5}, {5, 0}, {5, 1}, {5, 2}, {5, 3}, {5, 4}, {5, 5}, \
                            {6, 3}, {6, 4}, {6, 5}, {6, 0}, {6, 1}, {6, 2} \
}
// clang-format on
#endif

#define LAYOUT_DEFAULT LAYOUT

// ==========================================================================
// Layer identifiers and macros
// ==========================================================================
#include "keys.h"

#ifdef DEFINE_KEYMAP
#define QUICK_TAP_TERM 150

// Layer identifiers used directly in the keymap
enum layers { DEF = 0, LWR = 1, RSE = 2, ADJ = 3 };

// clang-format off
// Macro 0: ZM_numdot (Alt + 4 6)
const MacroStep MACRO_NUMDOT[] = {M_DN(K_LALT), M_D(40),     M_DN(K_KP4), M_UP(K_KP4), M_D(40),
                                  M_DN(K_KP6),  M_UP(K_KP6), M_D(40),     M_UP(K_LALT)};

// Macro 1: ZM_grtsgn (Alt + 6 2)
const MacroStep MACRO_GRTSGN[] = {M_DN(K_LALT), M_D(40),     M_DN(K_KP6), M_UP(K_KP6), M_D(40),
                                  M_DN(K_KP2),  M_UP(K_KP2), M_D(40),     M_UP(K_LALT)};

// Macro registration in global array
const Macro keyboard_macros[] = {[0] = {MACRO_NUMDOT, sizeof(MACRO_NUMDOT) / sizeof(MACRO_NUMDOT[0]), MACRO_NO_LAYER},
                                 [1] = {MACRO_GRTSGN, sizeof(MACRO_GRTSGN) / sizeof(MACRO_GRTSGN[0]), MACRO_NO_LAYER}};

// Define total number of macros for firmware
const uint8_t keyboard_macros_count = sizeof(keyboard_macros) / sizeof(keyboard_macros[0]);
// clang-format on

#define ___ K_TRNS // Transparent key
// #define K_NO K_NULL // Null / No action

// Flat keymap: one entry per key in LAYOUT order
// clang-format off
const uint32_t keymap[][NUM_KEYS] = {
#ifdef MINI
    [DEF] = {
        K_Q,    K_W,    K_E,    K_R,    K_T,    K_Y,    K_U,    K_I,    K_O,    K_P, \
        HT(K_LCTL, K_A), K_S, K_D, K_F, K_G,    K_H,    K_J,    K_K,    K_L,    HT(K_RCTL, K_SCLN), \
        HT(K_LALT, K_Z), K_X, K_C, K_V, K_B,    K_N,    K_M,    K_COMM, K_DOT,  HT(K_RALT, K_SLSH), \
        HT(MO(RSE), K_TAB), HT(K_LSFT, K_SPC), HT(MO(LWR), K_ENT), HT(MO(LWR), K_ESC), HT(K_RSFT, K_BSPC), HT(MO(RSE), K_DEL)
    },

    [LWR] = {
        K_KP_ASTERISK, K_7, K_8, K_9, MK(MOD_LSHIFT, K_EQL), MK(MOD_LSHIFT, K_1), MK(MOD_LSHIFT, K_2), MK(MOD_LSHIFT, K_3), MK(MOD_LSHIFT, K_4), MK(MOD_LSHIFT, K_5), \
        K_KP_SLASH,    K_4, K_5, K_6, K_MINS,                MK(MOD_LSHIFT, K_6), MK(MOD_LSHIFT, K_7), MK(MOD_LSHIFT, K_8), MK(MOD_LSHIFT, K_9), MK(MOD_LSHIFT, K_0), \
        K_0,           K_1, K_2, K_3, M(0),                  MK(MOD_LGUI, K_SPC), K_F4,                K_F5,                K_F6,                K_F7, \
        HT(MO(ADJ), K_TAB), ___, ___, ___, ___, HT(MO(ADJ), K_DEL)
    },

    [RSE] = {
        K_VOLU, K_PGUP, K_NO,                           K_HOME, K_PAUS, K_0,  K_HOME, K_NO, K_PGUP, K_VOLU, \
        K_VOLD, K_LEFT, K_UP,                           K_DOWN, K_RIGHT,K_LEFT,K_DOWN,K_UP, K_RIGHT,K_VOLD, \
        K_MUTE, K_PGDN, MK(MOD_LGUI | MOD_LSHIFT, K_S), K_END,  K_NO,   K_0,  K_END,  M(1), K_PGDN, K_MUTE, \
        ___, ___, HT(MO(ADJ), K_ENT), HT(MO(ADJ), K_ESC), ___, ___
    },

    [ADJ] = {
        K_BOOT, K_NO,   K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, \
        K_NO,   K_NO,   K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, \
        K_NO,   K_NLCK, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, K_NO, \
        ___, K_NO, ___, ___, K_NO, ___
    }
#else
    // ------------------------------------------------------------------------------------------------
    // LAYER 0: DEFAULT
    // Key order: row0_L, row0_R, row1_L, row1_R, row2_L, row2_R, thumbs
    // Left thumbs:  HT(MO(RSE), K_TAB), HT(K_LSFT, K_SPC), HT(MO(LWR), K_ENT)
    // Right thumbs: HT(MO(LWR), K_ESC), HT(K_RSFT, K_BSPC), HT(MO(RSE), K_DEL)
    // ------------------------------------------------------------------------------------------------
    [DEF] = {
        HT(K_LGUI, K_RBRC), K_Q,    K_W,    K_E,    K_R,    K_T,    K_Y,    K_U,    K_I,    K_O,    K_P,    HT(K_RGUI, K_LBRC), \
        HT(K_LCTL, K_GRAV), K_A,    K_S,    K_D,    K_F,    K_G,    K_H,    K_J,    K_K,    K_L,    K_SCLN, HT(K_RCTL, K_QUOT), \
        HT(K_LALT, K_BKSL), K_Z,    K_X,    K_C,    K_V,    K_B,    K_N,    K_M,    K_COMM, K_DOT,  K_SLSH, HT(K_RALT, K_MINS), \
        HT(MO(RSE), K_TAB), HT(K_LSFT, K_SPC), HT(MO(LWR), K_ENT), HT(MO(LWR), K_ESC), HT(K_RSFT, K_BSPC), HT(MO(RSE), K_DEL)
    },

    // ------------------------------------------------------------------------------------------------
    // LAYER 1: LOWER (LWR)
    // ------------------------------------------------------------------------------------------------
    [LWR] = {
        HT(K_LGUI, K_CAPS), K_KP_ASTERISK,       K_7,    K_8,    K_9,    MK(MOD_LSHIFT, K_EQL), MK(MOD_LSHIFT, K_1), MK(MOD_LSHIFT, K_2), MK(MOD_LSHIFT, K_3), MK(MOD_LSHIFT, K_4), MK(MOD_LSHIFT, K_5), HT(K_RGUI, K_F1), \
        HT(K_LCTL, K_APP),  K_KP_SLASH,          K_4,    K_5,    K_6,    K_MINS,                MK(MOD_LSHIFT, K_6), MK(MOD_LSHIFT, K_7), MK(MOD_LSHIFT, K_8), MK(MOD_LSHIFT, K_9), MK(MOD_LSHIFT, K_0), HT(K_RALT, K_F2), \
        HT(K_LALT, K_EQL),  K_0,                 K_1,    K_2,    K_3,    M(0),                  MK(MOD_LGUI, K_SPC), K_F4,                K_F5,                K_F6,                K_F7,                HT(K_RALT, K_F3), \
        HT(MO(ADJ), K_TAB), ___, ___, ___, ___, HT(MO(ADJ), K_DEL)
    },

    // ------------------------------------------------------------------------------------------------
    // LAYER 2: RAISE (RSE)
    // ------------------------------------------------------------------------------------------------
    [RSE] = {
        K_LGUI, K_VOLU, K_PGUP, K_NO,                          K_HOME, K_PAUS, K_0,    K_HOME, K_NO, K_PGUP, K_VOLU, K_RGUI, \
        K_LCTL, K_VOLD, K_LEFT, K_UP,                          K_DOWN, K_RIGHT,K_LEFT, K_DOWN, K_UP, K_RIGHT,K_VOLD, K_RALT, \
        K_LALT, K_MUTE, K_PGDN, MK(MOD_LGUI | MOD_LSHIFT, K_S),K_END, K_NO,   K_0,    K_END,  M(1), K_PGDN, K_MUTE, K_RALT, \
        ___, ___, HT(MO(ADJ), K_ENT), HT(MO(ADJ), K_ESC), ___, ___
    },

    // ------------------------------------------------------------------------------------------------
    // LAYER 3: ADJUST (ADJ)
    // ------------------------------------------------------------------------------------------------
    [ADJ] = {
        K_BOOT,        K_RGB_VAI, K_RGB_TOGG, K_RGB_PREV, K_RGB_NEXT, K_RGB_RST, K_NO, K_RGB_PREV, K_RGB_NEXT, K_RGB_TOGG, K_RGB_VAI, K_NO, \
        K_NO,          K_RGB_VAD, K_RGB_HUI,  K_RGB_HUD,  K_RGB_SAI,  K_RGB_SAD, K_NO, K_RGB_HUD,  K_RGB_HUI,  K_RGB_SAD,  K_RGB_VAD, K_NO, \
        K_NO,          K_NLCK,    K_RGB_SPD,  K_RGB_SPI,  K_NO,       K_NO,      K_NO, K_NO,       K_RGB_SPD,  K_RGB_SPI,  K_NO,      K_NO, \
        ___, K_NO, ___, ___, K_NO, ___
    }
#endif
};
// clang-format on

const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
#endif // DEFINE_KEYMAP

/* --- Status & Indicator LEDs --- */
#define LED_PINS {PM_LED}

#define LED_HID_CAPS_LOCK 0 // Index in LED_PINS for diagnostic heartbeat LED (PM_LED)

#endif // CONFIG_H
