#pragma once

// hal_gpio.h supplies pin_t and hal_gpio_snapshot_t before including this file.
#include "stm32l4xx.h"

#define HAL_GPIO_LEVEL_IRQ_SUPPORTED 1

static inline GPIO_TypeDef *studio_gpio_port(pin_t pin) {
    return (GPIO_TypeDef *)(GPIOA_BASE + 0x400U * (pin / 16U));
}

void hal_gpio_set_open_drain(pin_t pin);

static inline void hal_gpio_put(pin_t pin, bool value) {
    const uint32_t mask = 1UL << (pin % 16U);
    studio_gpio_port(pin)->BSRR = value ? mask : mask << 16;
}

static inline bool hal_gpio_get(pin_t pin) {
    return (studio_gpio_port(pin)->IDR & (1UL << (pin % 16U))) != 0;
}

static inline hal_gpio_snapshot_t hal_gpio_snapshot(void) {
    return (hal_gpio_snapshot_t){
        .p0 = GPIOA->IDR | (GPIOB->IDR << 16),
        .p1 = GPIOC->IDR,
    };
}
