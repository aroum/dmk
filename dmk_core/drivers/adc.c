#include "hal_adc.h"

__attribute__((weak)) void hal_adc_init(pin_t pin) {
    (void)pin;
}

__attribute__((weak)) uint16_t hal_adc_read(pin_t pin) {
    (void)pin;
    return 0;
}
