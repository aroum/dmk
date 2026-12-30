#include "FreeRTOS.h"
#include "hooks.h"
#include "keyboard.h"
#include "layer_leds.h"
#include "pin_defs.h"
#include "task.h"
#include "tusb.h"
#include <stdbool.h>
#include <stdint.h>

static const pin_t layer_led_pins[] = {PM_15, PM_14, PM_16, PM_10};
LAYER_LEDS_DEFINE(layer_leds, layer_led_pins, false)
extern volatile bool usb_mounted;

static void subscriber_early_init(void) {
    layer_leds_init();
}

static void subscriber_layer_change(uint8_t active_layer) {
    layer_leds_select(active_layer);
}

TickType_t keyboard_platform_timeout(void) {
    return keyboard_power_saving_enabled() ? pdMS_TO_TICKS(20) : portMAX_DELAY;
}

void keyboard_platform_tick(TickType_t now) {
    (void)now;
    layer_leds_set_blanked(keyboard_power_saving_enabled() && (!usb_mounted || tud_suspended()));
}

DMK_HOOK_SUBSCRIBER(module_hooks, .early_init = subscriber_early_init, .layer_change = subscriber_layer_change);
