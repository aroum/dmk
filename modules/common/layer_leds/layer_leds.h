#ifndef DMK_LAYER_LEDS_H
#define DMK_LAYER_LEDS_H

#include "hal_gpio.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Define a fixed set of LEDs so the compiler can specialize the GPIO loops.
#define LAYER_LEDS_DEFINE(name, led_pins, is_active_low)                                      \
    _Static_assert(sizeof(led_pins) / sizeof((led_pins)[0]) <= UINT8_MAX, "too many LEDs");  \
    static uint8_t name##_selected_layer;                                                     \
    static bool name##_blanked;                                                               \
    static void name##_update(uint8_t layer) {                                                \
        for (uint8_t i = 0; i < sizeof(led_pins) / sizeof((led_pins)[0]); i++) {             \
            hal_gpio_put((led_pins)[i], (!name##_blanked && i == layer) != (is_active_low)); \
        }                                                                                     \
    }                                                                                         \
    static void name##_init(void) {                                                           \
        for (uint8_t i = 0; i < sizeof(led_pins) / sizeof((led_pins)[0]); i++) {             \
            hal_gpio_init((led_pins)[i]);                                                     \
            hal_gpio_set_dir((led_pins)[i], true);                                            \
        }                                                                                     \
        name##_update(0);                                                                     \
    }                                                                                         \
    static void name##_select(uint8_t layer) {                                                \
        name##_selected_layer = layer;                                                        \
        name##_update(layer);                                                                 \
    }                                                                                         \
    static inline void name##_set_blanked(bool blanked) {                                     \
        if (name##_blanked != blanked) {                                                      \
            name##_blanked = blanked;                                                         \
            name##_update(name##_selected_layer);                                             \
        }                                                                                     \
    }

#endif
