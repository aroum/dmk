#include "app_util.h"
#include "hal_gpio.h"
#include "nrf.h"
#include "nrf_delay.h"
#include "nrf_gpio.h"
#include "nrf_nvic.h"

void hal_gpio_init(pin_t gpio) {
    (void)gpio;
}

void hal_gpio_set_dir(pin_t gpio, bool is_output) {
    if (is_output) {
        nrf_gpio_cfg_output(gpio);
    } else {
        nrf_gpio_cfg_input(gpio, NRF_GPIO_PIN_NOPULL);
    }
}

void hal_gpio_pull_down(pin_t gpio) {
    nrf_gpio_cfg_input(gpio, NRF_GPIO_PIN_PULLDOWN);
}

void hal_gpio_pull_up(pin_t gpio) {
    nrf_gpio_cfg_input(gpio, NRF_GPIO_PIN_PULLUP);
}

void hal_sleep_us(uint32_t us) {
    nrf_delay_us(us);
}

void platform_init(void) {
    // FreeRTOS and peripheral IRQs use the application's vectors after UF2 boot.
    SCB->VTOR = CODE_START;
    __DSB();
    __ISB();
#ifdef NRF_EXTERNAL_VCC_ENABLE_PIN
    nrf_gpio_pin_set(NRF_EXTERNAL_VCC_ENABLE_PIN);
    nrf_gpio_cfg_output(NRF_EXTERNAL_VCC_ENABLE_PIN);
#endif
}

void platform_system_reset(void) {
    NVIC_SystemReset();
    for (;;) {
    }
}

void platform_bootloader_jump(void) {
    NRF_POWER->GPREGRET = 0x57;
    NVIC_SystemReset();
}

#if defined(HAL_GPIO_LEVEL_IRQ_SUPPORTED)
#include "config.h"

#if defined(MATRIX_SCAN_IRQ)
#include "FreeRTOS.h"

static const pin_t *level_irq_pins;
static size_t level_irq_count;
static bool (*level_irq_callback)(void);
static nrf_gpio_pin_sense_t level_irq_sense;

static void gpio_level_irq_fire(void) {
    hal_gpio_level_irq_enable(false);
    bool task_woken = level_irq_callback();
    portYIELD_FROM_ISR(task_woken);
}

void hal_gpio_level_irq_enable(bool enabled) {
    NRF_GPIOTE->INTENCLR = GPIOTE_INTENCLR_PORT_Msk;
    NRF_GPIOTE->EVENTS_PORT = 0;
    (void)NRF_GPIOTE->EVENTS_PORT;
    for (size_t i = 0; i < level_irq_count; ++i)
        nrf_gpio_cfg_sense_set(level_irq_pins[i], enabled ? level_irq_sense : NRF_GPIO_PIN_NOSENSE);
    if (enabled)
        NRF_GPIOTE->INTENSET = GPIOTE_INTENSET_PORT_Msk;
}

void GPIOTE_IRQHandler(void) {
    if ((NRF_GPIOTE->INTENSET & GPIOTE_INTENSET_PORT_Msk) && NRF_GPIOTE->EVENTS_PORT)
        gpio_level_irq_fire();
}

void hal_gpio_level_irq_init(const pin_t *pins, size_t count, bool active_high, bool (*callback)(void)) {
    level_irq_pins = pins;
    level_irq_count = count;
    level_irq_callback = callback;
    level_irq_sense = active_high ? NRF_GPIO_PIN_SENSE_HIGH : NRF_GPIO_PIN_SENSE_LOW;
    hal_gpio_level_irq_enable(false);
    NVIC_SetPriority(GPIOTE_IRQn, 6);
    NVIC_ClearPendingIRQ(GPIOTE_IRQn);
    NVIC_EnableIRQ(GPIOTE_IRQn);
}
#endif
#endif
