#include "studio_led.h"

#include "hal_gpio.h"

// PA4..PA7 select LED 1..4, PA8..PA10 are R/G/B, PA14 is the rail gate.
#define LED_SELECT_MASK (0x0FUL << 4)
#define LED_COLOR_MASK (0x07UL << 8)
#define LED_RAIL (1UL << 14)

static void configure_open_drain(uint8_t pin) {
    // Contract: write ODR first, then OTYPER, OSPEEDR, PUPDR, AFR, and MODER
    // last, so the pin never passes through push-pull HIGH. The caller has
    // already released the pin (ODR = 1).
    const uint32_t mode_mask = 3UL << (pin * 2U);
    GPIOA->OTYPER |= 1UL << pin;
    GPIOA->OSPEEDR &= ~mode_mask;
    GPIOA->PUPDR &= ~mode_mask;
    // AFR stays at AF0 (open-drain output uses the ODR register directly).
    GPIOA->MODER = (GPIOA->MODER & ~mode_mask) | (1UL << (pin * 2U));
}

void studio_led_init(void) {
    // Release every open-drain pin and drop the rail before changing modes.
    GPIOA->ODR = (GPIOA->ODR | LED_SELECT_MASK | LED_COLOR_MASK) & ~LED_RAIL;

    for (unsigned pin = 4; pin <= 10; ++pin)
        configure_open_drain(pin);

    // PA14 rail: push-pull output, no pull, low speed, starts LOW (off).
    const uint32_t rail_mask = 3UL << (14 * 2U);
    GPIOA->OTYPER &= ~LED_RAIL;
    GPIOA->OSPEEDR &= ~rail_mask;
    GPIOA->PUPDR &= ~rail_mask;
    GPIOA->MODER = (GPIOA->MODER & ~rail_mask) | (1UL << (14 * 2U));
}

void studio_led_set(uint8_t led_mask, uint8_t color_mask) {
    uint32_t select_bits = 0;
    uint32_t color_bits = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (led_mask & (1U << i))
            select_bits |= 1UL << (4 + i);
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (color_mask & (1U << i))
            color_bits |= 1UL << (8 + i);
    }

    const uint32_t pins = LED_SELECT_MASK | LED_COLOR_MASK;
    if (!led_mask) {
        GPIOA->BSRR = pins;             // Release every select and color.
        GPIOA->BSRR = LED_RAIL << 16;   // Drop the rail.
        return;
    }
    GPIOA->BSRR = LED_RAIL;                                  // Rail on first.
    GPIOA->BSRR = pins;                                      // Release all.
    GPIOA->BSRR = (select_bits | color_bits) << 16;          // Drive active pins low.
}
