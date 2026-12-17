#ifndef STUDIO_BEHAVIOR_H
#define STUDIO_BEHAVIOR_H

#include <stdint.h>

enum {
    STUDIO_LED_MODE_CAPS,
    STUDIO_LED_MODE_OFF,
    STUDIO_LED_MODE_FN,
    STUDIO_LED_MODE_ALT_BASE,
    STUDIO_LED_MODE_BLE
};

uint8_t studio_indicator_mode(void);
uint8_t studio_gesc_ignore(void);
uint8_t studio_gesc_overrides(void);

#endif
