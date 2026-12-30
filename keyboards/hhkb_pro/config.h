#ifndef CONFIG_H
#define CONFIG_H

#define VIAL_KEYBOARD_NAME "HHKB Professional"
#define VIAL_PRODUCT_ID 0x4014
#define VIA_PROTOCOL_MATRIX_ROWS 5
#ifdef HHKB_JIS
#define VIA_FIXED_LAYOUT_OPTIONS 1U
#else
#define VIA_FIXED_LAYOUT_OPTIONS 0U
#endif
#define VIA_V3 1
#define VIA_FULL_SETTINGS_RESET 1
#define HHKB_COMPACT_STORAGE 1
#ifdef HHKB_HYBRID
#define HHKB_VIA_MODEL_VERSION 4U
#else
#define HHKB_VIA_MODEL_VERSION 2U
#endif
#if defined(HHKB_KEY_OVERRIDES) && HHKB_KEY_OVERRIDES
#define HHKB_KEY_OVERRIDE_COUNT 16
#define VIA_FIRMWARE_VERSION (HHKB_VIA_MODEL_VERSION + 4U)
#else
#define VIA_FIRMWARE_VERSION HHKB_VIA_MODEL_VERSION
#endif
#define DYNAMIC_KEYMAP_MAX_LAYERS 4

/*
 * VIAL & VIA GUI Support:
 * Set to 1 (or leave #define VIAL) to enable runtime GUI keymap remap and custom EC tuning menus.
 * To completely disable Vial/VIA and save flash/RAM, comment out '#define VIAL' below:
 * // #define VIAL
 */
#ifndef VIAL
#define VIAL 1
#endif
#define DEBUG_CONSOLE_ENABLE 1
#define CONSOLE_BUF_SIZE 128
#ifndef NO_GAMEPAD
#define NO_GAMEPAD
#endif
#ifdef HHKB_JIS
#define DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE 64
#else
#define DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE 224
#endif

#include "pin_defs.h"

#if defined(HHKB_MIDI) && HHKB_MIDI && !defined(ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS)
#define ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS 100u
#endif

#define DEFAULT_MCU stm32l072
#define DMK_PLATFORM_DIR "modules/stm32"
#define TAPPING_TERM_DEFAULT 220
#define PERMISSIVE_HOLD 1
#define HOLD_TAP_TAP_PREFERRED 0
#define QUICK_TAP_TERM 150
// USB scans follow SOF by default. Override at build time for timing comparisons.
#ifndef HHKB_SOF_LOCK
#define HHKB_SOF_LOCK 1
#endif
#ifndef HHKB_SOF_MARGIN_US
#define HHKB_SOF_MARGIN_US 150
#endif
/*
 * HHKB_PFU_CHANNEL (default 1): the stock vendor HID channel, as far as firmware updates need it
 * (modules/pfu_channel). A flasher or the official tool can then find the keyboard, read its identity
 * and hand over to PFU's updater, so SW6 is not the only way back. 0 removes the interface.
 */
#ifndef HHKB_PFU_CHANNEL
#define HHKB_PFU_CHANNEL 1
#endif
#ifndef HHKB_SCAN_DIAGNOSTICS
#define HHKB_SCAN_DIAGNOSTICS 1
#endif

// JIS scan defaults. Command-line definitions can override each flag.
#if defined(HHKB_JIS) && !defined(HHKB_SCAN_JIS_PACKED)
#define HHKB_SCAN_JIS_PACKED 1
#endif
#if defined(HHKB_HYBRID) && defined(HHKB_JIS)
#ifndef HHKB_SCAN_ROW_ORDER
#define HHKB_SCAN_ROW_ORDER 1
#endif
#ifndef HHKB_SCAN_USB_FAST
#define HHKB_SCAN_USB_FAST 1
#endif
#endif

/* --- Matrix Geometry --- */
#ifdef HHKB_JIS
#define MATRIX_ROWS 5
#define NUM_ROWS 5
#define NUM_KEYS 69
#define HHKB_ROW_MASK 0x0C07U
#define HHKB_ROW_BITS {1U, 2U, 4U, 0x400U, 0x800U}
#define LAYOUT                                                                                                         \
    {                                                                                                                  \
        {4, 0},  {4, 3},  {4, 2},  {4, 4},  {4, 5},  {4, 6},  {4, 7},  {4, 11}, {4, 8},  {4, 9}, {4, 10}, {4, 12},     \
        {4, 14}, {4, 13}, {2, 13}, {2, 0},  {2, 3},  {2, 2},  {2, 4},  {2, 5},  {2, 6},  {2, 7}, {2, 11}, {2, 8},      \
        {2, 9},  {2, 10}, {2, 12}, {2, 14}, {0, 13}, {0, 0},  {0, 3},  {0, 2},  {0, 4},  {0, 5}, {0, 6},  {0, 7},      \
        {0, 11}, {0, 8},  {0, 9},  {0, 10}, {0, 12}, {0, 14}, {3, 0},  {3, 3},  {3, 2},  {3, 4}, {3, 5},  {3, 6},      \
        {3, 7},  {3, 11}, {3, 8},  {3, 9},  {3, 10}, {3, 12}, {3, 14}, {3, 13}, {4, 1},  {1, 1}, {1, 3},  {0, 1},      \
        {3, 1},  {1, 6},  {1, 11}, {1, 8},  {1, 9},  {1, 10}, {1, 12}, {1, 14}, {1, 13},                               \
    }
#else
#define MATRIX_ROWS 4
#define NUM_ROWS 4
#define NUM_KEYS 60
#define HHKB_ROW_MASK 0x0407U
#define HHKB_ROW_BITS {1U, 2U, 4U, 0x400U}
#endif
#define MATRIX_COLS 15
#define MATRIX_REPORT_BATCH
#define QUEUE_DEF_SIZE 48
#define KEYBOARD_REPORT_QUEUE_LENGTH 16
// Keep numeric for the VIA JSON generator, which reads these defines directly.
#define NUM_COLS 15
#if MATRIX_ROWS != NUM_ROWS || MATRIX_COLS != NUM_COLS
#error "HHKB matrix dimensions must match VIA dimensions"
#endif

// {ROW, COL} coordinate mapping from physical key position to EC matrix
// clang-format off
#ifndef HHKB_JIS
#define LAYOUT { \
    {1, 0}, {1, 3}, {1, 1}, {1, 2}, {1, 4}, {1, 5}, {1, 6}, {1, 7}, {1, 11}, {1, 8}, {1, 9}, {1, 10}, {1, 12}, {1, 14}, {1, 13}, \
    {2, 0}, {2, 3}, {2, 1}, {2, 2}, {2, 4}, {2, 5}, {2, 7}, {2, 11}, {2, 8}, {2, 9}, {2, 10}, {2, 12}, {2, 14}, {2, 13}, \
    {3, 0}, {3, 3}, {3, 1}, {3, 2}, {0, 5}, {2, 6}, {3, 7}, {3, 11}, {3, 8}, {3, 9}, {3, 10}, {3, 12}, {3, 14}, \
    {0, 0}, {0, 1}, {0, 2}, {3, 4}, {3, 5}, {3, 6}, {0, 7}, {0, 11}, {0, 8}, {0, 9}, {0, 12}, {0, 14}, {3, 13}, \
            {0, 3}, {0, 4},                 {0, 6},                   {0, 10}, {0, 13} \
}
#endif
#define LAYOUT_DEFAULT LAYOUT
// clang-format on

/* --- Matrix Connection Mode --- */
// Custom EC electrostatic capacitive scanning driver
#define CUSTOM_MATRIX 1
#define MATRIX_TYPE CUSTOM

/* --- Row Drive Pins --- */
// PB0, PB1, PB2, PB10

/* --- Column Select Multiplexer Pins --- */
// Dual 4051 Demux: U1 (cols 0-7, PC6) and U2 (cols 8-14, PB15)
#define HHKB_U1_PIN C6
#define HHKB_U2_PIN B15
#define HHKB_MUX_ADDR_PINS {B12, B13, B14}

/* --- Analog & Strobe Control Pins --- */
#define HHKB_POWER_PIN C14    // Power switch for sensor board
#define HHKB_OPAMP_EN_PIN C7  // OpAmp enable
#define HHKB_DISCHARGE_PIN C8 // Capacitor discharge switch
#define HHKB_ADC_CHANNEL 1    // ADC1_IN1 on PA1

/* --- DIP Switches (Active Low) --- */
#define HHKB_DIP_PINS {A3, A4, A5, A6, A7, C4}

/*
 * SW6 Operation Mode:
 * Option 1 (Emergency Recovery): Set HHKB_SW6_REBOOT_TO_BANK1 1
 *   - SW6 ON: EMERGENCY ONLY! Triggers failsafe recovery into Bank 1 by:
 *             1. Setting EEPROM status byte 0x08080348 = 0x01 (Bank 2 broken).
 *             2. Zeroing EEPROM CRC tag at 0x08080370 (invalidates Bank 2 checksum).
 *             3. Erasing the first Flash page (128 B) of Bank 2 at 0x08010000
 *                from a RAM-resident function with interrupts disabled,
 *                destroying SP and Reset vectors so Bank 1 bootloader
 *                cannot jump into Bank 2 regardless of its own validation logic.
 *             4. System reset via NVIC_SystemReset().
 *             The stock Bank 1 bootloader then stays in firmware update mode
 *             until Bank 2 is reflashed (PFU Keymap Tool or hhkb_flasher.py).
 *             NOTE: In normal operation, SW6 MUST ALWAYS BE OFF!
 *   - SW6 OFF: Normal operation; DMK boots in Bank 2.
 *
 * Option 2 (Stock Power Saving): Comment out or set HHKB_SW6_REBOOT_TO_BANK1 0
 *   - SW6 OFF: Power Saving Enabled (no key wakeup from USB suspend).
 *   - SW6 ON:  Power Saving Disabled (immediate key wakeup).
 */
#ifndef HHKB_SW6_REBOOT_TO_BANK1
#define HHKB_SW6_REBOOT_TO_BANK1 1
#endif

/* --- Status & Indicator LEDs --- */
#define LED_PINS {A8, A9}
// HHKB module owns both LED outputs.

// Layer identifiers
enum layers { BASE = 0, HHKB = 1, BASE_2 = 2, HHKB_2 = 3 };
#ifdef HHKB_JIS
#define HHKB_SPACE_INDEX 61
#else
#define HHKB_SPACE_INDEX 57
#endif

#ifdef DEFINE_KEYMAP
#include "keys.h"

#define ___ K_TRNS

// clang-format off
/**
 * 60-key HHKB Classic Layout:
 * Row 0 (15): Esc, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, -, =, \, `
 * Row 1 (14): Tab, Q, W, E, R, T, Y, U, I, O, P, [, ], Backspace
 * Row 2 (13): LCtrl, A, S, D, F, G, H, J, K, L, ;, ', Enter
 * Row 3 (13): LShift, Z, X, C, V, B, N, M, ,, ., /, RShift, MO(HHKB)
 * Row 4 (5):  LAlt, LGui, Space, RGui, RAlt
 */
#ifdef HHKB_JIS
#define HHKB_JIS_BASE(fn) { \
    K_ESC, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0, K_MINS, K_EQL, K_JYEN, K_BSPC, \
    K_TAB, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P, K_LBRC, K_RBRC, K_ENT, \
    K_LCTL, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, K_SCLN, K_QUOT, K_NUHS, \
    K_LSFT, K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_COMM, K_DOT, K_SLSH, K_RO, K_UP, K_RSFT, \
    MO(fn), K_GRAV, K_LGUI, K_LALT, K_INT5, K_SPC, K_INT4, K_KANA, K_RALT, MO(fn), K_LEFT, K_DOWN, K_RGHT \
}
const uint32_t keymap[][NUM_KEYS] = {
    [BASE] = HHKB_JIS_BASE(HHKB),
#ifdef MIDI_USB
    [HHKB] = {[0 ... 14] = K_TRNS, [15] = K_CAPS, [16 ... HHKB_SPACE_INDEX - 1] = K_TRNS, [HHKB_SPACE_INDEX] = DF(BASE_2), [HHKB_SPACE_INDEX + 1 ... NUM_KEYS - 1] = K_TRNS},
#else
    [HHKB] = {[0 ... NUM_KEYS - 1] = K_TRNS, [15] = K_CAPS},
#endif
#if defined(HHKB_MIDI) && HHKB_MIDI
    [BASE_2] = {
        MIDI_NOTE_C_SHARP_1, MIDI_NOTE_D_SHARP_1, K_NO, MIDI_NOTE_F_SHARP_1, MIDI_NOTE_G_SHARP_1, MIDI_NOTE_A_SHARP_1, K_NO, K_NO, MIDI_NOTE_A_SHARP_3, K_NO, MIDI_NOTE_C_SHARP_4, MIDI_NOTE_D_SHARP_4, K_NO, MIDI_NOTE_G_4, MIDI_ALL_NOTES_OFF,
        MIDI_NOTE_D_1, MIDI_NOTE_E_1, MIDI_NOTE_F_1, MIDI_NOTE_G_1, MIDI_NOTE_A_1, MIDI_NOTE_B_1, K_NO, MIDI_NOTE_A_3, MIDI_NOTE_B_3, MIDI_NOTE_C_4, MIDI_NOTE_D_4, MIDI_NOTE_E_4, MIDI_NOTE_F_4, MIDI_NOTE_F_SHARP_4,
        MIDI_SUSTAIN, MIDI_NOTE_C_SHARP_2, MIDI_NOTE_D_SHARP_2, K_NO, MIDI_NOTE_F_SHARP_2, MIDI_NOTE_G_SHARP_2, MIDI_NOTE_A_SHARP_2, K_NO, MIDI_NOTE_C_SHARP_3, MIDI_NOTE_D_SHARP_3, K_NO, MIDI_NOTE_F_SHARP_3, MIDI_NOTE_G_SHARP_3,
        MIDI_NOTE_C_2, MIDI_NOTE_D_2, MIDI_NOTE_E_2, MIDI_NOTE_F_2, MIDI_NOTE_G_2, MIDI_NOTE_A_2, MIDI_NOTE_B_2, MIDI_NOTE_C_3, MIDI_NOTE_D_3, MIDI_NOTE_E_3, MIDI_NOTE_F_3, K_NO, K_NO, MIDI_NOTE_G_3,
        MO(HHKB_2), K_NO, MIDI_TRANSPOSE_DOWN, MIDI_TRANSPOSE_UP, K_NO, MIDI_MODULATION, K_NO, K_NO, MIDI_PITCH_BEND_DOWN, MO(HHKB_2), MIDI_PITCH_BEND_UP, K_NO, K_NO,
    },
    [HHKB_2] = {
        ___, (MIDI_CHANNEL_1 + 0), (MIDI_CHANNEL_1 + 1), (MIDI_CHANNEL_1 + 2), (MIDI_CHANNEL_1 + 3), (MIDI_CHANNEL_1 + 4), (MIDI_CHANNEL_1 + 5), (MIDI_CHANNEL_1 + 6), (MIDI_CHANNEL_1 + 7), (MIDI_CHANNEL_1 + 8), (MIDI_CHANNEL_1 + 9), (MIDI_CHANNEL_1 + 10), (MIDI_CHANNEL_1 + 11), (MIDI_CHANNEL_1 + 12), (MIDI_CHANNEL_1 + 13),
        ___, MIDI_OCTAVE_DOWN, MIDI_OCTAVE_UP, (MIDI_TRANSPOSE_N6 + 6), ___, ___, ___, ___, ___, ___, ___, ___, ___, ___,
        MIDI_OCTAVE_0, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___,
        ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___,
        ___, ___, ___, ___, ___, DF(BASE), ___, ___, ___, ___, ___, ___, ___,
    },
#else
    [BASE_2] = HHKB_JIS_BASE(HHKB_2),
    [HHKB_2] = {[0 ... NUM_KEYS - 1] = K_TRNS, [15] = K_CAPS},
#endif
};
#else
const uint32_t keymap[][NUM_KEYS] = {
    // -------------------------------------------------------------------------
    // LAYER 0: BASE (Default HHKB Layout)
    // -------------------------------------------------------------------------
    [BASE] = {
        K_ESC,  K_1,    K_2,    K_3,    K_4,    K_5,    K_6,    K_7,    K_8,    K_9,    K_0,    K_MINS, K_EQL,  K_BKSL, K_GRAV,
        K_TAB,  K_Q,    K_W,    K_E,    K_R,    K_T,    K_Y,    K_U,    K_I,    K_O,    K_P,    K_LBRC, K_RBRC, K_BSPC,
        K_LCTL, K_A,    K_S,    K_D,    K_F,    K_G,    K_H,    K_J,    K_K,    K_L,    K_SCLN, K_QUOT, K_ENT,
        K_LSFT, K_Z,    K_X,    K_C,    K_V,    K_B,    K_N,    K_M,    K_COMM, K_DOT,  K_SLSH, K_RSFT, MO(HHKB),
                K_LALT, K_LGUI,                 K_SPC,                  K_RGUI, K_RALT
    },

    // -------------------------------------------------------------------------
    // LAYER 1: HHKB (Fn Layer)
    // -------------------------------------------------------------------------
    [HHKB] = {
        K_PWR,  K_F1,   K_F2,   K_F3,   K_F4,   K_F5,   K_F6,   K_F7,   K_F8,   K_F9,   K_F10,  K_F11,  K_F12,  K_INS,  K_DEL,
        K_CAPS, ___,    ___,    ___,    ___,    ___,    ___,    ___,    K_PSCR, K_SLCK, K_PAUS, K_UP,   ___,    K_BSPC,
        ___,    K_VOLD, K_VOLU, K_MUTE, ___,    ___,    K_PAST, K_PSLS, K_HOME, K_PGUP, K_LEFT, K_RGHT, K_PENT,
        ___,    ___,    ___,    ___,    ___,    ___,    K_PPLS, K_PMNS, K_END,  K_PGDN, K_DOWN, ___,    ___,
#ifdef MIDI_USB
                ___,    ___,                    DF(BASE_2),             ___,    ___
#else
                ___,    ___,                    ___,                    ___,    ___
#endif
    },
#if defined(HHKB_MIDI) && HHKB_MIDI
    [BASE_2] = {
        MIDI_NOTE_C_SHARP_1, MIDI_NOTE_D_SHARP_1, K_NO, MIDI_NOTE_F_SHARP_1, MIDI_NOTE_G_SHARP_1, MIDI_NOTE_A_SHARP_1, K_NO, K_NO, MIDI_NOTE_A_SHARP_3, K_NO, MIDI_NOTE_C_SHARP_4, MIDI_NOTE_D_SHARP_4, K_NO, MIDI_NOTE_G_4, MIDI_ALL_NOTES_OFF,
        MIDI_NOTE_D_1, MIDI_NOTE_E_1, MIDI_NOTE_F_1, MIDI_NOTE_G_1, MIDI_NOTE_A_1, MIDI_NOTE_B_1, K_NO, MIDI_NOTE_A_3, MIDI_NOTE_B_3, MIDI_NOTE_C_4, MIDI_NOTE_D_4, MIDI_NOTE_E_4, MIDI_NOTE_F_4, MIDI_NOTE_F_SHARP_4,
        MIDI_SUSTAIN, MIDI_NOTE_C_SHARP_2, MIDI_NOTE_D_SHARP_2, K_NO, MIDI_NOTE_F_SHARP_2, MIDI_NOTE_G_SHARP_2, MIDI_NOTE_A_SHARP_2, K_NO, MIDI_NOTE_C_SHARP_3, MIDI_NOTE_D_SHARP_3, K_NO, MIDI_NOTE_F_SHARP_3, MIDI_NOTE_G_SHARP_3,
        MIDI_NOTE_C_2, MIDI_NOTE_D_2, MIDI_NOTE_E_2, MIDI_NOTE_F_2, MIDI_NOTE_G_2, MIDI_NOTE_A_2, MIDI_NOTE_B_2, MIDI_NOTE_C_3, MIDI_NOTE_D_3, MIDI_NOTE_E_3, MIDI_NOTE_F_3, MIDI_NOTE_G_3, MO(HHKB_2),
        MIDI_TRANSPOSE_DOWN, MIDI_TRANSPOSE_UP, MIDI_MODULATION, MIDI_PITCH_BEND_DOWN, MIDI_PITCH_BEND_UP,
    },
    [HHKB_2] = {
        ___, (MIDI_CHANNEL_1 + 0), (MIDI_CHANNEL_1 + 1), (MIDI_CHANNEL_1 + 2), (MIDI_CHANNEL_1 + 3), (MIDI_CHANNEL_1 + 4), (MIDI_CHANNEL_1 + 5), (MIDI_CHANNEL_1 + 6), (MIDI_CHANNEL_1 + 7), (MIDI_CHANNEL_1 + 8), (MIDI_CHANNEL_1 + 9), (MIDI_CHANNEL_1 + 10), (MIDI_CHANNEL_1 + 11), (MIDI_CHANNEL_1 + 12), (MIDI_CHANNEL_1 + 13),
        ___, MIDI_OCTAVE_DOWN, MIDI_OCTAVE_UP, (MIDI_TRANSPOSE_N6 + 6), ___, ___, ___, ___, ___, ___, ___, ___, ___, ___,
        MIDI_OCTAVE_0, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___,
        ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___, ___,
        ___, ___, DF(BASE), ___, ___,
    },
#else
    [BASE_2] = {
        K_ESC,  K_1,    K_2,    K_3,    K_4,    K_5,    K_6,    K_7,    K_8,    K_9,    K_0,    K_MINS, K_EQL,  K_BKSL, K_GRAV,
        K_TAB,  K_Q,    K_W,    K_E,    K_R,    K_T,    K_Y,    K_U,    K_I,    K_O,    K_P,    K_LBRC, K_RBRC, K_BSPC,
        K_LCTL, K_A,    K_S,    K_D,    K_F,    K_G,    K_H,    K_J,    K_K,    K_L,    K_SCLN, K_QUOT, K_ENT,
        K_LSFT, K_Z,    K_X,    K_C,    K_V,    K_B,    K_N,    K_M,    K_COMM, K_DOT,  K_SLSH, K_RSFT, MO(HHKB_2),
                K_LALT, K_LGUI,                 K_SPC,                  K_RGUI, K_RALT
    },

    // -------------------------------------------------------------------------
    // LAYER 1: HHKB (Fn Layer)
    // -------------------------------------------------------------------------
    [HHKB_2] = {
        K_PWR,  K_F1,   K_F2,   K_F3,   K_F4,   K_F5,   K_F6,   K_F7,   K_F8,   K_F9,   K_F10,  K_F11,  K_F12,  K_INS,  K_DEL,
        K_CAPS, ___,    ___,    ___,    ___,    ___,    ___,    ___,    K_PSCR, K_SLCK, K_PAUS, K_UP,   ___,    K_BSPC,
        ___,    K_VOLD, K_VOLU, K_MUTE, ___,    ___,    K_PAST, K_PSLS, K_HOME, K_PGUP, K_LEFT, K_RGHT, K_PENT,
        ___,    ___,    ___,    ___,    ___,    ___,    K_PPLS, K_PMNS, K_END,  K_PGDN, K_DOWN, ___,    ___,
                ___,    ___,                    ___,                    ___,    ___
    }
#endif
};
// clang-format on

#endif
const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
#endif // DEFINE_KEYMAP

#endif // CONFIG_H
