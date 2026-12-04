#include "MDR32FxQI_config.h"

void platform_usb_irq_init(void) {
    NVIC_SetPriority(USB_IRQn, 6);
}

void platform_usb_midi_poll(void) {}
