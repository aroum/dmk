#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#include "config.h"

#ifndef CFG_TUSB_MCU
#if defined(MCU_baikal)
#define CFG_TUSB_MCU OPT_MCU_BMCU
#elif defined(MCU_nrf52840)
#define CFG_TUSB_MCU OPT_MCU_NRF5X
#define CFG_TUD_NRF_NRFX_VERSION 1
#elif defined(MCU_milandr)
#define CFG_TUSB_MCU OPT_MCU_NONE
#define TUP_DCD_ENDPOINT_MAX 4
#define CFG_TUD_ENDPPOINT_MAX 4
#define EPNUM_VIAL_OUT 0x02
#define EPNUM_VIAL_IN 0x83
#else
#define CFG_TUSB_MCU OPT_MCU_RP2040
#endif
#endif
#if defined(MCU_baikal) && defined(HIGH_SPEED_USB)
#define BOARD_TUD_MAX_SPEED OPT_MODE_HIGH_SPEED
#define CFG_TUD_MAX_SPEED OPT_MODE_HIGH_SPEED
#define BOARD_DEVICE_RHPORT_SPEED OPT_MODE_HIGH_SPEED
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_HIGH_SPEED)
#else
#define BOARD_DEVICE_RHPORT_SPEED OPT_MODE_FULL_SPEED
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#endif
#define BOARD_DEVICE_RHPORT_NUM 0
#ifndef BOARD_TUD_RHPORT
#define BOARD_TUD_RHPORT 0
#endif

#define CFG_TUD_ENDPOINT0_SIZE 64

#if defined(DEBUG_CONSOLE_ENABLE) && defined(VIAL)
#define CFG_TUD_HID (3 + CFG_TUD_HID_PFU)
#elif defined(VIAL)
#define CFG_TUD_HID (2 + CFG_TUD_HID_PFU)
#else
#define CFG_TUD_HID (1 + CFG_TUD_HID_PFU)
#endif
#if defined(HHKB_HYBRID) && HHKB_PFU_CHANNEL
/* HHKB Hybrid: one more HID interface, the stock vendor channel (keyboards/hhkb_pro/modules/pfu_channel). */
#define CFG_TUD_HID_PFU 1
#else
#define CFG_TUD_HID_PFU 0
#endif
#define CFG_TUD_CDC 0

#ifdef MIDI_USB
#define CFG_TUD_MIDI 1
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 64
#else
#define CFG_TUD_MIDI 0
#endif

#define CFG_TUD_HID_EP_BUFSIZE 32
#define CFG_TUD_CDC_RX_BUFSIZE 64
#define CFG_TUD_CDC_TX_BUFSIZE 64

#endif // _TUSB_CONFIG_H_
