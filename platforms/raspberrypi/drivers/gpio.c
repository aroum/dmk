#include "hardware/gpio.h"
#include "hal_gpio.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"

void hal_gpio_init(pin_t gpio) {
    gpio_init(gpio);
}

void hal_gpio_set_dir(pin_t gpio, bool is_output) {
    gpio_set_dir(gpio, is_output);
}

void hal_gpio_pull_down(pin_t gpio) {
    gpio_pull_down(gpio);
}

void hal_gpio_pull_up(pin_t gpio) {
    gpio_pull_up(gpio);
}

void hal_sleep_us(uint32_t us) {
    sleep_us(us);
}

void platform_init(void) {}

void platform_system_reset(void) {
    watchdog_reboot(0, 0, 1);
    for (;;)
        tight_loop_contents();
}

void platform_bootloader_jump(void) {
    reset_usb_boot(0, 0);
}

#if defined(HAL_GPIO_LEVEL_IRQ_SUPPORTED)
#include "config.h"

#if defined(MATRIX_SCAN_IRQ)
#include "FreeRTOS.h"
#include "hardware/irq.h"

static const pin_t *level_irq_pins;
static size_t level_irq_count;
static bool (*level_irq_callback)(void);
static uint32_t level_irq_event;

static void gpio_level_irq_fire(void) {
    hal_gpio_level_irq_enable(false);
    bool task_woken = level_irq_callback();
    portYIELD_FROM_ISR(task_woken);
}

void hal_gpio_level_irq_enable(bool enabled) {
    for (size_t i = 0; i < level_irq_count; ++i)
        gpio_set_irq_enabled(level_irq_pins[i], level_irq_event, enabled);
}

static void gpio_level_irq_handler(void) {
    for (size_t i = 0; i < level_irq_count; ++i) {
        if (gpio_get_irq_event_mask(level_irq_pins[i]) & level_irq_event) {
            gpio_level_irq_fire();
            return;
        }
    }
}

void hal_gpio_level_irq_init(const pin_t *pins, size_t count, bool active_high, bool (*callback)(void)) {
    level_irq_pins = pins;
    level_irq_count = count;
    level_irq_callback = callback;
    level_irq_event = active_high ? GPIO_IRQ_LEVEL_HIGH : GPIO_IRQ_LEVEL_LOW;
    uint64_t mask = 0;
    for (size_t i = 0; i < level_irq_count; ++i)
        mask |= UINT64_C(1) << level_irq_pins[i];
    gpio_add_raw_irq_handler_masked64(mask, gpio_level_irq_handler);
    irq_set_priority(IO_IRQ_BANK0, PICO_DEFAULT_IRQ_PRIORITY);
    irq_set_enabled(IO_IRQ_BANK0, true);
}
#endif
#endif
