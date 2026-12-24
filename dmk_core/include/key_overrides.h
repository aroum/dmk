#ifndef DMK_KEY_OVERRIDES_H
#define DMK_KEY_OVERRIDES_H

#include <stdint.h>

#ifdef DMK_KEY_OVERRIDE_COUNT
// The VIA fields and the on-device record use the same byte order.
// Modifiers use the four low HID bits, matching either side. Zero disables the rule.
typedef struct {
    uint8_t modifiers;
    uint8_t layer;
    uint8_t input;
    uint8_t output;
} dmk_key_override_t;

extern dmk_key_override_t key_overrides[DMK_KEY_OVERRIDE_COUNT];
#endif
#endif
