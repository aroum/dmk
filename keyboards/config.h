#ifndef CONFIG_H
#define CONFIG_H

// Default target microcontroller for DMK build system
#define DEFAULT_MCU rp2040

/* --- Modular Subsystem Options --- */
#define NO_MOUSE
#define NO_GAMEPAD
#define NO_MIDI
#define NO_LED

// === Vial / VIA GUI Configuration ===
// Protocol 12 for usevia.app
#define VIA_V3
#define VIAL_KEYBOARD_NAME "GCK_Keyboard"
#define VIAL_VENDOR_ID 0xCAFE
#define VIAL_PRODUCT_ID 0x4001

#include "pin_defs.h"

/* --- Matrix Settings --- */
#define MATRIX_TYPE COL2ROW
#define DEBOUNCE 10

// Row and column pins
#define ROW_PINS { GPIO29, GPIO28, GPIO27, GPIO26 }
#define COL_PINS { GPIO0, GPIO1, GPIO2, GPIO3, GPIO4, GPIO5, GPIO8, GPIO9, GPIO10, GPIO11, GPIO12, GPIO24, GPIO25 }

/* --- RGB Backlight --- */
#define RGB_NUM 1
#define RGB_PIN GPIO14

/* --- Keymap Matrix --- */
#define NUM_ROWS 4
#define NUM_COLS 13
#define NUM_KEYS 48

// {ROW, COL} coordinate mapping
// clang-format off
#define LAYOUT { \
    {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7}, {0, 8}, {0, 9}, {0, 10}, {0, 11}, {0, 12}, \
    {1, 0}, {1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {1, 6}, {1, 7}, {1, 8}, {1, 9}, {1, 10}, {1, 11}, {1, 12}, \
    {2, 0}, {2, 1}, {2, 2}, {2, 3}, {2, 4}, {2, 5}, {2, 6}, {2, 7}, {2, 8}, {2, 9}, {2, 10}, {2, 11}, {2, 12}, \
    {3, 0}, {3, 1}, {3, 2}, {3, 5}, {3, 8}, {3, 9}, {3, 10}, {3, 11}, {3, 12} \
}
#define LAYOUT_DEFAULT LAYOUT
// clang-format on

#ifdef DEFINE_KEYMAP
#define DEF 0
#define LOWER 1
#define RAISE 2

// Flat keymaps: one entry per key in LAYOUT order
// clang-format off
const uint32_t keymap[][NUM_KEYS] = {
    [DEF] = {
        K_ESC, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P, K_LBRC, K_RBRC, \
        K_TAB, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, K_SCLN, K_QUOT, K_ENT, \
        K_LSHIFT, K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_COMM, K_DOT, K_SLSH, K_BSLS, K_RSHIFT, \
        K_LCTRL, K_LGUI, K_LALT, K_SPC, K_RALT, K_RGUI, K_MENU, K_RCTRL, K_BSPC
    },
    [LOWER] = {
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, \
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, \
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, \
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS
    },
    [RAISE] = {
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, \
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, \
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, \
        K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS, K_TRNS
    }
};

const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);

const Macro keyboard_macros[] = {};
const uint8_t keyboard_macros_count = 0;

// clang-format on
#endif

#endif // CONFIG_H
