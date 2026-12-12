#pragma once

#include <stdint.h>

extern const uint8_t studio_boot_report[34];
void studio_boot_request(uint8_t instance, const uint8_t *report, uint16_t length);
void studio_boot_task(void);

#define DMK_USB_HID_EXTENSION_LEN TUD_HID_INOUT_DESC_LEN
#define DMK_USB_HID_EXTENSION_DESCRIPTOR(itf) \
    TUD_HID_INOUT_DESCRIPTOR(itf, 0, HID_ITF_PROTOCOL_NONE, sizeof(studio_boot_report), 0x05, 0x84, 32, 1)
#define DMK_USB_HID_EXTENSION_REPORT studio_boot_report
#define DMK_USB_HID_EXTENSION_REQUEST studio_boot_request
#define DMK_USB_HID_EXTENSION_TASK() studio_boot_task()
