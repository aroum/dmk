#ifndef PFU_USB_EXTENSION_H
#define PFU_USB_EXTENSION_H

#if defined(HHKB_PFU_CHANNEL) && HHKB_PFU_CHANNEL
#include "pfu_channel.h"

#ifndef EPNUM_PFU_OUT
#define EPNUM_PFU_OUT 0x05
#endif
#ifndef EPNUM_PFU_IN
#define EPNUM_PFU_IN 0x84
#endif

#define DMK_USB_HID_EXTENSION_LEN TUD_HID_INOUT_DESC_LEN
#define DMK_USB_HID_EXTENSION_DESCRIPTOR(interface_number)                                                             \
    TUD_HID_INOUT_DESCRIPTOR(interface_number, 0, HID_ITF_PROTOCOL_NONE, sizeof(pfu_channel_report_desc),              \
                             EPNUM_PFU_OUT, EPNUM_PFU_IN, 64, 1)
#define DMK_USB_HID_EXTENSION_REPORT pfu_channel_report_desc
#define DMK_USB_HID_EXTENSION_REQUEST pfu_channel_request
#define DMK_USB_HID_EXTENSION_TASK pfu_channel_task
#endif

#endif
