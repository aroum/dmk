#ifndef STUDIO_BEHAVIOR_H
#define STUDIO_BEHAVIOR_H

#include <stdbool.h>
#include <stdint.h>

enum {
    STUDIO_LED_MODE_CAPS,
    STUDIO_LED_MODE_OFF,
    STUDIO_LED_MODE_LAYER,
    STUDIO_LED_MODE_ALT_BASE,
    STUDIO_LED_MODE_BLE
};

enum {
    STUDIO_LED_EVENT_AUTO,
    STUDIO_LED_EVENT_OFF,
    STUDIO_LED_EVENT_CAPS,
    STUDIO_LED_EVENT_LAYER,
    STUDIO_LED_EVENT_DEFAULT_2,
    // Values 5–9 were used by the local draft for radio and battery events.
    STUDIO_LED_EVENT_HEARTBEAT = 10
};

uint8_t studio_indicator_event(unsigned led, uint8_t *hue, uint8_t *saturation);
uint8_t studio_indicator_mode(void);
bool studio_indicator_color(uint8_t *hue, uint8_t *saturation);
uint8_t studio_gesc_ignore(void);
uint8_t studio_gesc_overrides(void);

#endif
