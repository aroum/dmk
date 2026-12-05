#include "tusb.h"
#include <stdbool.h>

#ifdef MCU_rp2350
#include "hardware/irq.h"

void platform_usb_irq_init(void) {
    irq_set_priority(USBCTRL_IRQ, 0x80);
}
#endif

bool is_master(void) {
    return tud_mounted();
}
