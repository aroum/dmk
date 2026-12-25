#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef HHKB_KEY_OVERRIDE_COUNT
// The VIA fields and the on-device record use the same byte order.
typedef struct {
    uint8_t modifiers;
    uint8_t layer;
    uint8_t input;
    uint8_t output;
} hhkb_key_override_t;

#ifdef HHKB_STUDIO_KEY_OVERRIDES
#define hhkb_key_overrides (vial_storage.data.key_overrides)
#else
extern hhkb_key_override_t hhkb_key_overrides[HHKB_KEY_OVERRIDE_COUNT];
#endif
void hhkb_cancel_overrides(void);
bool hhkb_grave_escape_active(void);
#endif
