#pragma once

#include <stdint.h>

// Status RGB LEDs above the top row: PA4..PA7 select LED 1..4, PA8..PA10 are the
// R/G/B color lines, PA14 gates the LED rail. Selects and colors are open-drain
// (a cleared pin is "on"); the rail is push-pull (HIGH = on). See
// docs/en/hw.md and the Larandar led-protocol.md for the electrical contract.
enum {
    STUDIO_LED_COUNT = 4,
    STUDIO_LED_1 = 1U << 0,
    STUDIO_LED_2 = 1U << 1,
    STUDIO_LED_3 = 1U << 2,
    STUDIO_LED_4 = 1U << 3,
    STUDIO_LED_RED = 1U << 0,
    STUDIO_LED_GREEN = 1U << 1,
    STUDIO_LED_BLUE = 1U << 2,
    STUDIO_LED_YELLOW = STUDIO_LED_RED | STUDIO_LED_GREEN,
    STUDIO_LED_WHITE = STUDIO_LED_RED | STUDIO_LED_GREEN | STUDIO_LED_BLUE,
};

// Configure the LED pins (open-drain selects/colors, push-pull rail) and leave
// everything dark with the rail dropped. The R/G/B lines are driven by TIM1 PWM
// (~1 kHz, 8-bit) so brightness can be varied for breathing effects.
void studio_led_init(void);

// Static mask: light the given LEDs (STUDIO_LED_x mask) in the given color
// (RGB mask) at full brightness. A zero led_mask turns every LED off and drops
// the rail.
void studio_led_set(uint8_t led_mask, uint8_t color_mask);
// Each entry is 0xRRGGBB. Zero turns the corresponding LED off.
void studio_led_set_frame(const uint32_t colors[STUDIO_LED_COUNT]);

// Dimmed mask: same as studio_led_set, but the active color channels are driven
// at `brightness` (0 = off, 255 = full) instead of full on.
void studio_led_set_brightness(uint8_t led_mask, uint8_t color_mask, uint8_t brightness);
