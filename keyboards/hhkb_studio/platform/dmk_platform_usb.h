#pragma once

#include "studio_radio.h"

#define DMK_ALTERNATE_HID_REPORT studio_radio_hid
#define DMK_USB_HID_OUTPUT_ENABLED studio_radio_usb_enabled

#define DMK_USB_ON_BATTERY() (!studio_vbus_present())
void dmk_usb_platform_enable(void);
void dmk_usb_platform_disable(void);
#ifdef STUDIO_LANGUAGE_MODEL
uint8_t studio_typing_target(unsigned report_count);
#endif

static inline bool dmk_usb_platform_clock_ready(void) {
    return true;
}
