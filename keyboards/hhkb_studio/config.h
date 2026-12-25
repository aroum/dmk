#pragma once

#include "pin_defs.h"

#ifndef HHKB_KEY_OVERRIDES
#define HHKB_KEY_OVERRIDES 1
#endif
#if HHKB_KEY_OVERRIDES
#define HHKB_KEY_OVERRIDE_COUNT 16
#define HHKB_STUDIO_KEY_OVERRIDES 1
#include "../hhkb_pro/modules/key_overrides/hhkb_key_overrides.h"
#endif

#define DEFAULT_MCU stm32l433
// The Studio drives its RGB LEDs through studio_led.c, not the core LED driver,
// so LED_PINS stays undefined. Defining LED_PIN still links dmk_core led.c so
// led_set_hid_state() dispatches hooks_dispatch_hid_led_change() — the USB host
// LED report that carries Caps Lock. Physical LED writes stay off because
// LED_PINS is not set.
#define LED_PIN 1
#define MATRIX_TYPE_ROW2COL
#ifndef MATRIX_SCAN_IRQ
#define MATRIX_SCAN_IRQ
#endif
#define MATRIX_ACTIVE_LOW
#define MATRIX_IO_DELAY_US 5
#define MATRIX_BETWEEN_OUTPUTS_US 5

#define ROW_PINS                                                                                                       \
    {STUDIO_PIN_B(15), STUDIO_PIN_B(14), STUDIO_PIN_B(13), STUDIO_PIN_B(12), STUDIO_PIN_B(11), STUDIO_PIN_B(10)}
#define COL_PINS                                                                                                       \
    {STUDIO_PIN_C(15), STUDIO_PIN_C(14), STUDIO_PIN_C(2), STUDIO_PIN_C(12), STUDIO_PIN_C(11),                          \
     STUDIO_PIN_C(10), STUDIO_PIN_C(9),  STUDIO_PIN_C(8), STUDIO_PIN_C(7),  STUDIO_PIN_C(6),                           \
     STUDIO_PIN_C(0),  STUDIO_PIN_C(4),  STUDIO_PIN_C(3), STUDIO_PIN_C(1),  STUDIO_PIN_C(13)}

#define NUM_ROWS 6
#define NUM_COLS 15
#define NUM_KEYS (NUM_ROWS * NUM_COLS)

#define STUDIO_ROW(r)                                                                                                  \
    {r, 0}, {r, 1}, {r, 2}, {r, 3}, {r, 4}, {r, 5}, {r, 6}, {r, 7}, {r, 8}, {r, 9}, {r, 10}, {r, 11}, {r, 12},         \
        {r, 13}, {r, 14}
#define LAYOUT {STUDIO_ROW(0), STUDIO_ROW(1), STUDIO_ROW(2), STUDIO_ROW(3), STUDIO_ROW(4), STUDIO_ROW(5)}
#define LAYOUT_DEFAULT LAYOUT

#define VIAL 1
#define VIAL_SETTINGS
#ifdef STUDIO_JIS
#define DMK_VIAL_SETTINGS_COUNT 50
#else
#define DMK_VIAL_SETTINGS_COUNT 49
#endif
#ifdef STUDIO_LANGUAGE_MODEL
#define VIA_FIRMWARE_VERSION 3U
#endif
// Report VIA v3 (protocol 12) so the official usevia.app can connect, while
// keeping VIAL enabled for the DMK DIA app (matching hhkb_pro).
#define VIA_V3 1
#define VIAL_VENDOR_ID 0xCAFE
#define VIAL_PRODUCT_ID 0x4015
#define VIAL_KEYBOARD_NAME "DMK HHKB Studio"
#ifdef STUDIO_JIS
#define VIA_FIXED_LAYOUT_OPTIONS 1U
#else
#define VIA_FIXED_LAYOUT_OPTIONS 0U
#endif
#define DMK_USB_HID_EXTENSION_HEADER "studio_boot_hid.h"
#define MIDI_USB 1

#ifdef DEFINE_KEYMAP
#include "keys.h"
#include "studio_pointer.h"

// Both layouts use stock switch coordinates and a physical middle-click.
#define S(r, c) [(r) * NUM_COLS + (c)]
// clang-format off
const uint32_t keymap[][NUM_KEYS] = {
#ifdef STUDIO_JIS
    {
        S(0, 0) = K_ESC, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0, K_MINS, K_EQL, K_DEL, K_BSPC,
        S(1, 0) = K_TAB, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P, K_LBRC, K_RBRC,
        S(1, 14) = K_JYEN,
        S(2, 0) = K_LCTL, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, K_SCLN, K_QUOT, K_NUHS,
        S(2, 14) = K_ENT,
        S(3, 0) = K_LSFT, K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_COMM, K_DOT, K_SLSH, K_RO, K_UP, K_RSFT,
        S(4, 0) = MO(1), K_GRV, K_LGUI, K_LALT, K_MHEN, K_SPC, K_HENK, K_KANA,
        S(4, 9) = K_RALT, MO(1), K_LEFT, K_DOWN, K_RGHT,
        S(5, 4) = MS_BTN1, MS_BTN3, MS_BTN2,
        S(STUDIO_FRONT_PAD_ROW, STUDIO_FRONT_PAD_FIRST_COL) = MS_WH_LEFT, MS_WH_RIGHT, MS_WH_LEFT, MS_WH_RIGHT,
    },
    {
        S(0, 1) = K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12, K_BSPC, K_DEL,
        S(1, 0) = K_CAPS,
        S(1, 8) = K_PSCR, K_SLCK, K_PAUS, K_UP,
        S(1, 14) = K_INS,
        S(2, 1) = K_VOLD, K_VOLU, K_MUTE, K_EJCT,
        S(2, 6) = K_KPAX, K_KPSL, K_HOME, K_PGUP, K_LEFT, K_RGHT,
        S(2, 14) = K_KPEN,
        S(3, 7) = K_KPPL, K_KPMI, K_END, K_PGDN, K_DOWN, K_RSFT,
        S(4, 11) = K_DEL, K_RGUI, K_LCTL,
    },
    {
        // Fn2 — transparent by default; remap in VIA/DIA.
        S(0, 0) = K_TRNS,
    },
    {
        // Fn3 — transparent by default; remap in VIA/DIA.
        S(0, 0) = K_TRNS,
    },
#else
    {
        S(0, 0) = K_ESC, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0, K_MINS, K_EQL, K_BSLS, K_GRV,
        S(1, 0) = K_TAB, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P, K_LBRC, K_RBRC, K_DEL, K_BSPC,
        S(2, 0) = K_LCTL, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, K_SCLN, K_QUOT,
        S(2, 14) = K_ENT,
        S(3, 0) = K_LSFT, K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_COMM, K_DOT, K_SLSH,
        S(3, 13) = K_RSFT, MO(1),
        S(4, 2) = K_LALT, K_LGUI,
        S(4, 5) = K_SPC,
        S(4, 8) = K_RGUI, K_RALT,
        S(5, 4) = MS_BTN1, MS_BTN3, MS_BTN2,
        S(5, 7) = MS_BTN1,
        S(5, 8) = MS_WH_UP, MS_WH_DOWN, MS_WH_UP, MS_WH_DOWN,
        S(STUDIO_FRONT_PAD_ROW, STUDIO_FRONT_PAD_FIRST_COL) = MS_WH_LEFT, MS_WH_RIGHT, MS_WH_LEFT, MS_WH_RIGHT,
    },
    {
        S(0, 0) = K_TRNS, K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12, K_INS, K_DEL,
        S(1, 0) = K_CAPS,
        S(1, 8) = K_PSCR, K_SLCK, K_PAUS, K_UP,
        S(1, 13) = K_BSPC, K_BSPC,
        S(2, 1) = K_VOLD, K_VOLU, K_MUTE, K_EJCT,
        S(2, 6) = K_KPAX, K_KPSL, K_HOME, K_PGUP, K_LEFT, K_RGHT,
        S(2, 14) = K_KPEN,
        S(3, 6) = K_KPPL, K_KPMI, K_END, K_PGDN, K_DOWN,
        S(4, 7) = K_STOP_KB,
    },
    {
        // Fn2 — transparent by default; remap in VIA/DIA.
        S(0, 0) = K_TRNS,
    },
    {
        // Fn3 — transparent by default; remap in VIA/DIA.
        S(0, 0) = K_TRNS,
    },
#endif
};
// clang-format on
const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
#undef S
#endif
