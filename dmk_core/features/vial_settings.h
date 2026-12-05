#ifndef DMK_VIAL_SETTINGS_H
#define DMK_VIAL_SETTINGS_H

#include "config.h"

#if defined(VIAL) && defined(VIAL_SETTINGS) && !defined(HHKB_COMPACT_STORAGE)
#define DMK_VIAL_SETTINGS
#include <stdint.h>
#ifndef COMBO_TERM_MS
#define COMBO_TERM_MS 50
#endif
#ifndef ONESHOT_TIMEOUT
#define ONESHOT_TIMEOUT 1500
#endif
#ifndef TAPPING_TERM_DEFAULT
#define TAPPING_TERM_DEFAULT 200
#endif
#ifndef MOUSEKEY_DELAY
#define MOUSEKEY_DELAY 150
#endif
#ifndef MOUSEKEY_INTERVAL
#define MOUSEKEY_INTERVAL 16
#endif
#ifndef MOUSEKEY_MAX_SPEED
#define MOUSEKEY_MAX_SPEED 10
#endif
#ifndef MOUSEKEY_TIME_TO_MAX
#define MOUSEKEY_TIME_TO_MAX 600
#endif
#ifndef MOUSEKEY_SCROLL_DELAY
#define MOUSEKEY_SCROLL_DELAY 90
#endif
#ifndef QUICK_TAP_TERM
#define QUICK_TAP_TERM 0
#endif

enum {
    VIAL_QS_COMBO_TERM = 2,
    VIAL_QS_ONESHOT_TIMEOUT = 6,
    VIAL_QS_TAPPING_TERM = 7,
    VIAL_QS_MOUSE_DELAY = 9,
    VIAL_QS_MOUSE_INTERVAL = 10,
    VIAL_QS_MOUSE_MOVE_DELTA = 11,
    VIAL_QS_MOUSE_MAX_SPEED = 12,
    VIAL_QS_MOUSE_TIME_TO_MAX = 13,
    VIAL_QS_MOUSE_WHEEL_DELAY = 14,
    VIAL_QS_MOUSE_WHEEL_INTERVAL = 15,
    VIAL_QS_MOUSE_WHEEL_MAX_SPEED = 16,
    VIAL_QS_MOUSE_WHEEL_TIME_TO_MAX = 17,
    VIAL_QS_TAP_CODE_DELAY = 18,
    VIAL_QS_PERMISSIVE_HOLD = 22,
    VIAL_QS_QUICK_TAP_TERM = 25,
};
uint16_t vial_settings_value(uint8_t id, uint16_t fallback);
#define VIAL_SETTINGS_VALUE(id, fallback) vial_settings_value(id, fallback)
#else
#define VIAL_SETTINGS_VALUE(id, fallback) (fallback)
#endif

#endif
