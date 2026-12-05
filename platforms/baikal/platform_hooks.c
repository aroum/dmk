#include "FreeRTOS.h"
#include "keyboard.h"
#include "tusb.h"
#include <stdbool.h>

extern volatile bool usb_mounted;

void platform_idle_hook(void) {
    if (keyboard_power_saving_enabled() && (!usb_mounted || tud_suspended())) {
        __asm__ volatile("wfi");
    }
}

bool is_master(void) {
    return tud_mounted();
}

void platform_usb_stack_init(void) {
    tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
    tusb_init(0, &dev_init);
}

void platform_usb_yield_from_isr(BaseType_t woken) {
    (void)woken;
}
