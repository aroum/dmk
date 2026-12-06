#include "hal_gpio.h"

void hal_gpio_init(pin_t pin) {
    GPIO_TypeDef *port = studio_gpio_port(pin);
    const uint32_t shift = 2U * (pin % 16U);
    port->MODER &= ~(3UL << shift);
    port->PUPDR &= ~(3UL << shift);
}

void hal_gpio_set_dir(pin_t pin, bool output) {
    GPIO_TypeDef *port = studio_gpio_port(pin);
    const uint32_t shift = 2U * (pin % 16U);
    if (output) {
        // Release the row before connecting its open-drain output driver.
        hal_gpio_put(pin, true);
        port->OTYPER |= 1UL << (pin % 16U);
    }
    port->MODER = (port->MODER & ~(3UL << shift)) | ((uint32_t)output << shift);
}

void hal_gpio_pull_up(pin_t pin) {
    GPIO_TypeDef *port = studio_gpio_port(pin);
    const uint32_t shift = 2U * (pin % 16U);
    port->PUPDR = (port->PUPDR & ~(3UL << shift)) | (1UL << shift);
}

void hal_gpio_pull_down(pin_t pin) {
    GPIO_TypeDef *port = studio_gpio_port(pin);
    const uint32_t shift = 2U * (pin % 16U);
    port->PUPDR = (port->PUPDR & ~(3UL << shift)) | (2UL << shift);
}

void hal_sleep_us(uint32_t us) {
    const uint32_t start = DWT->CYCCNT;
    while (DWT->CYCCNT - start < 40U * us) {
    }
}
