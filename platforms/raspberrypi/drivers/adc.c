#include "hardware/adc.h"
#include "hal_adc.h"
#include "hardware/gpio.h"

static bool s_adc_inited = false;

void hal_adc_init(pin_t pin) {
    if (!s_adc_inited) {
        adc_init();
        s_adc_inited = true;
    }
    if (pin >= 26 && pin <= 29) {
        adc_gpio_init(pin);
    }
}

uint16_t hal_adc_read(pin_t pin) {
    if (pin < 26 || pin > 29) {
        return 0;
    }
    if (!s_adc_inited) {
        adc_init();
        s_adc_inited = true;
    }
    adc_select_input(pin - 26);
    return adc_read();
}
