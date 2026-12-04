#include "vial.h"
#ifdef DMK_VIAL_SETTINGS
#include "hold_tap.h"
#endif
#include "FreeRTOS.h"
#include "hold_tap_keycode.h"
#include "keyboard.h"
#include "keys.h"
#include "matrix.h"
#include "queue.h"
#include "rgb.h"
#include "task.h"

#ifdef VIAL
#include "usb.h"
#include "vial_generated.h"

#ifndef VIA_PROTOCOL_MATRIX_ROWS
#define VIA_PROTOCOL_MATRIX_ROWS NUM_ROWS
#endif
#include <string.h>
#ifdef VIA_FULL_SETTINGS_RESET
#include "hal_gpio.h"
#endif

// Magic includes matrix dimensions so stale flash data is ignored after config changes
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
static const pin_t _enc_a_tmp[] = ENCODER_PINS_A;
#define _NUM_ENC ((uint32_t)(sizeof(_enc_a_tmp) / sizeof(_enc_a_tmp[0])))
#else
#define _NUM_ENC 0u
#endif
#define VIAL_EEPROM_MAGIC                                                                                              \
    (0x4D4B5649u ^ ((uint32_t)(NUM_ROWS) << 24) ^ ((uint32_t)(NUM_COLS) << 16) ^ ((uint32_t)(NUM_KEYS) << 8) ^         \
     _NUM_ENC ^ 0xFEEDC00Lu)

// Single unified storage buffer in RAM (eliminates duplicate 3.8KB staging buffer)
vial_storage_t vial_storage __attribute__((aligned(4)));

#ifdef MCU_milandr
#include "MDR32FxQI_eeprom.h"
#include "MDR32FxQI_rst_clk.h"

#define EEPROM_STORAGE_ADDR 0x0801F000
#endif

// Declarations of static layout structures and counts from keyboard.c/config.h
extern const uint32_t keymap[][NUM_KEYS];
extern const size_t keymap_layers;
extern int16_t keyboard_get_flat_key_index(uint8_t row, uint8_t col);

#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
extern uint32_t encoder_keymap_get_static(uint8_t lyr, uint8_t encoder_idx, uint8_t direction);
extern uint8_t encoder_get_count(void);
#endif

// Enums matching the VIA protocol specification
enum {
    VIA_GET_PROTOCOL_VERSION = 0x01,
    VIA_GET_KEYBOARD_VALUE = 0x02,
    VIA_SET_KEYBOARD_VALUE = 0x03,
    VIA_DYNAMIC_KEYMAP_GET_KEYCODE = 0x04,
    VIA_DYNAMIC_KEYMAP_SET_KEYCODE = 0x05,
    VIA_DYNAMIC_KEYMAP_RESET = 0x06,
    VIA_CUSTOM_SET_VALUE = 0x07,
    VIA_CUSTOM_GET_VALUE = 0x08,
    VIA_CUSTOM_SAVE = 0x09,
    VIA_EEPROM_RESET = 0x0A,
    VIA_BOOTLOADER_JUMP = 0x0B,
    VIA_DYNAMIC_KEYMAP_MACRO_GET_COUNT = 0x0C,
    VIA_DYNAMIC_KEYMAP_MACRO_GET_BUFFER_SIZE = 0x0D,
    VIA_DYNAMIC_KEYMAP_MACRO_GET_BUFFER = 0x0E,
    VIA_DYNAMIC_KEYMAP_MACRO_SET_BUFFER = 0x0F,
    VIA_DYNAMIC_KEYMAP_MACRO_RESET = 0x10,
    VIA_DYNAMIC_KEYMAP_GET_LAYER_COUNT = 0x11,
    VIA_DYNAMIC_KEYMAP_GET_BUFFER = 0x12,
    VIA_DYNAMIC_KEYMAP_SET_BUFFER = 0x13,
    VIA_DYNAMIC_KEYMAP_GET_ENCODER = 0x14,
    VIA_DYNAMIC_KEYMAP_SET_ENCODER = 0x15,
    VIA_VIAL = 0xFE
};

// Enums matching the Vial protocol specification
enum {
    VIAL_GET_KEYBOARD_ID = 0x00,
    VIAL_GET_SIZE = 0x01,
    VIAL_GET_KEYBOARD_DEF = 0x02,
    VIAL_GET_ENCODER = 0x03,
    VIAL_SET_ENCODER = 0x04,
    VIAL_GET_UNLOCK_STATUS = 0x05,
    VIAL_UNLOCK_START = 0x06,
    VIAL_UNLOCK_POLL = 0x07,
    VIAL_LOCK = 0x08,
    VIAL_SETTINGS_QUERY = 0x09,
    VIAL_SETTINGS_GET = 0x0A,
    VIAL_SETTINGS_SET = 0x0B,
    VIAL_SETTINGS_RESET = 0x0C,
    VIAL_DYNAMIC_ENTRY_OP = 0x0D
};

// Subcommands for GET_KEYBOARD_VALUE
enum {
    VIA_SUB_UPTIME = 0x01,
    VIA_SUB_LAYOUT_OPTIONS = 0x02,
    VIA_SUB_SWITCH_MATRIX_STATE = 0x03,
    VIA_SUB_FIRMWARE_VERSION = 0x04
};

// Helper function to map DMK mouse keycodes to Vial Protocol v6 keycodes
static uint8_t to_via_mouse_keycode(uint8_t dmk_kc) {
    if (dmk_kc >= HID_KEY_MOUSE_UP && dmk_kc <= HID_KEY_MOUSE_BTN5)
        return 0xCD + (dmk_kc - HID_KEY_MOUSE_UP);
    if (dmk_kc >= HID_KEY_MOUSE_WH_UP && dmk_kc <= HID_KEY_MOUSE_ACCEL2)
        return 0xD9 + (dmk_kc - HID_KEY_MOUSE_WH_UP);
    return dmk_kc;
}

// Helper function to map Vial Protocol v6 mouse keycodes to DMK mouse keycodes
static uint8_t from_via_mouse_keycode(uint8_t via_kc) {
#ifndef NO_MOUSE
    if (via_kc >= 0xCD && via_kc <= 0xD5)
        return HID_KEY_MOUSE_UP + (via_kc - 0xCD);
    if (via_kc >= 0xD9 && via_kc <= 0xDF)
        return HID_KEY_MOUSE_WH_UP + (via_kc - 0xD9);
#endif
    return via_kc;
}

static uint8_t to_via_mod_mask(uint8_t dmk_mod) {
    // VIA has a single side selector; reject mixed-side masks.
    if ((dmk_mod & 0xF0) && (dmk_mod & 0x0F))
        return 0xff;
    // Unlike a modifier HID keycode, this argument is always a bitmask.
    return (dmk_mod & 0xF0) ? (uint8_t)(0x10 | (dmk_mod >> 4) | (dmk_mod & 0x0F)) : (dmk_mod & 0x0F);
}

static uint8_t to_via_mods(uint8_t dmk_mod) {
    // If given an HID modifier keycode (0xE0..0xE7), map to single VIA modifier value
    switch (dmk_mod) {
    case HID_KEY_CONTROL_LEFT:
        return 0x01;
    case HID_KEY_SHIFT_LEFT:
        return 0x02;
    case HID_KEY_ALT_LEFT:
        return 0x04;
    case HID_KEY_GUI_LEFT:
        return 0x08;
    case HID_KEY_CONTROL_RIGHT:
        return 0x11;
    case HID_KEY_SHIFT_RIGHT:
        return 0x12;
    case HID_KEY_ALT_RIGHT:
        return 0x14;
    case HID_KEY_GUI_RIGHT:
        return 0x18;
    default:
        break;
    }

    return to_via_mod_mask(dmk_mod);
}

static uint8_t from_via_mods(uint8_t via_mod) {
    // VIA bit 4 selects the side; bits 0..3 select Ctrl/Shift/Alt/GUI.
    // HID uses the same four bits in the low (left) or high (right) nibble.
    uint8_t mask = via_mod & 0x0F;
    return (via_mod & 0x10) ? (uint8_t)(mask << 4) : mask;
}

// VIA 0x00A8..0x00BE <-> consumer-page usage. One table serves both
// directions, replacing two mirrored 23-case switches.
static const uint16_t via_consumer_usage[] = {
    0xE2,  // 0x00A8 KC_AUDIO_MUTE
    0xE9,  // 0x00A9 KC_AUDIO_VOL_UP
    0xEA,  // 0x00AA KC_AUDIO_VOL_DOWN
    0xB5,  // 0x00AB KC_MEDIA_NEXT_TRACK
    0xB6,  // 0x00AC KC_MEDIA_PREV_TRACK
    0xB7,  // 0x00AD KC_MEDIA_STOP
    0xCD,  // 0x00AE KC_MEDIA_PLAY_PAUSE
    0x183, // 0x00AF KC_MEDIA_SELECT
    0xB8,  // 0x00B0 KC_MEDIA_EJECT
    0x18A, // 0x00B1 KC_MAIL
    0x192, // 0x00B2 KC_CALCULATOR
    0x194, // 0x00B3 KC_MY_COMPUTER
    0x221, // 0x00B4 KC_WWW_SEARCH
    0x223, // 0x00B5 KC_WWW_HOME
    0x224, // 0x00B6 KC_WWW_BACK
    0x225, // 0x00B7 KC_WWW_FORWARD
    0x226, // 0x00B8 KC_WWW_STOP
    0x227, // 0x00B9 KC_WWW_REFRESH
    0x22A, // 0x00BA KC_WWW_FAVORITES
    0xB3,  // 0x00BB KC_MEDIA_FAST_FORWARD
    0xB4,  // 0x00BC KC_MEDIA_REWIND
    0x6F,  // 0x00BD KC_BRIGHTNESS_UP
    0x70,  // 0x00BE KC_BRIGHTNESS_DOWN
};
#define VIA_CONSUMER_FIRST 0x00A8
#define VIA_CONSUMER_COUNT (sizeof(via_consumer_usage) / sizeof(via_consumer_usage[0]))

// Helper function to map DMK 32-bit keycodes to VIA 16-bit keycodes
uint16_t to_via_keycode(uint32_t dmk_key) {
#ifdef HHKB_GRAVE_ESCAPE
    if (dmk_key == 0x7e00 || dmk_key == 0x7e01)
        return 0;
#endif
#ifdef HHKB_GRAVE_ESCAPE
    if (dmk_key == 0x7c16u)
        return 0x7c16u;
#endif
    if ((dmk_key & 0xFF000000u) == DMK_OS || (dmk_key & 0xFF000000u) == DMK_MK) {
        if (to_via_mod_mask((dmk_key >> 8) & 255) == 0xff)
            return 0;
    }
    if ((dmk_key & 0xFF000000u) == DMK_OS) {
        if (dmk_key & 0x10000u)
            return 0x52A0u | to_via_mod_mask((dmk_key >> 8) & 0xFF);
        return 0x5280u | (dmk_key & 0x0F);
    }
    if (dmk_key == K_TRNS)
        return 0x0001;
    if ((dmk_key & 0xFF000000) == DMK_CONSUMER) {
        uint16_t usage = (uint16_t)(dmk_key & 0xFFFF);
        for (uint16_t i = 0; i < VIA_CONSUMER_COUNT; i++) {
            if (via_consumer_usage[i] == usage)
                return (uint16_t)(VIA_CONSUMER_FIRST + i);
        }
        return 0x0000;
    }
    if (dmk_key == K_PWR)
        return 0x00A5; // KC_SYSTEM_POWER
    if (dmk_key == K_SLEP)
        return 0x00A6; // KC_SYSTEM_SLEEP
    if (dmk_key == K_WAKE)
        return 0x00A7; // KC_SYSTEM_WAKE
    if (dmk_key >= K_RGB_TOGG && dmk_key <= K_RGB_RST)
        return (uint16_t)dmk_key;
    if (dmk_key == K_BOOTLOADER)
        return 0x7C00;
    if (dmk_key >= 0xC0 && dmk_key <= 0xDF)
        return 0x7700 + (dmk_key - 0xC0);
    if ((dmk_key & 0xFF000000) == DMK_MO)
        return 0x5220 | (dmk_key & 0xFF);
    if ((dmk_key & 0xFF000000) == DMK_TG)
        return 0x5260 | (dmk_key & 0xFF);

    // VIA/QMK ranges from bf39l's PR #26; reject unsupported layers, never wrap.
    if ((dmk_key & 0xFF000000) == DMK_TO || (dmk_key & 0xFF000000) == DMK_DF)
        return (dmk_key & 0xFFFFFF) < 16 ? (((dmk_key & 0xFF000000) == DMK_TO ? 0x5200 : 0x5240) | (dmk_key & 15)) : 0;
    if (DMK_IS_HT(dmk_key)) {
        uint32_t hold, tap;
        uint8_t ms;
        if (!ht_decode(dmk_key, &hold, &tap, &ms) || tap > 0xFF)
            return 0;
        uint8_t kc = to_via_mouse_keycode((uint8_t)tap);
        if ((hold & 0xFF000000u) == DMK_MO)
            return 0x4000 | ((hold & 15) << 8) | kc;
        if ((hold & 0xFF000000u) == DMK_MK && to_via_mod_mask((hold >> 8) & 255) == 0xff)
            return 0;
        if ((hold & 0xFF000000u) == DMK_MK)
            return 0x2000 | (to_via_mod_mask((hold >> 8) & 0xFF) << 8) | kc;
        if (hold >= HID_KEY_CONTROL_LEFT && hold <= HID_KEY_GUI_RIGHT)
            return 0x2000 | (to_via_mods((uint8_t)hold) << 8) | kc;
        // VIA/QMK has no representation for arbitrary key/key or tap-layer HT.
        return 0;
    }
    if ((dmk_key & 0xFF000000) == DMK_MK) {
        return (to_via_mod_mask((dmk_key >> 8) & 0xFF) << 8) | to_via_mouse_keycode(dmk_key & 0xFF);
    }
    if (dmk_key >= L_0 && dmk_key <= L_15)
        return 0x5220 | (dmk_key - L_0);
#ifndef NO_MIDI
    if ((dmk_key >= 0x7100 && dmk_key <= 0x71FF) || (dmk_key >= 0x7A00 && dmk_key <= 0x7AFF))
        return (uint16_t)dmk_key;
#endif
#ifndef NO_GAMEPAD
    if (dmk_key >= 0x7200 && dmk_key <= 0x723F)
        return (uint16_t)dmk_key;
#endif
    if (dmk_key >= 0x7E00 && dmk_key <= 0x7F3F)
        return (uint16_t)dmk_key;
#ifndef NO_MOUSE
    if (dmk_key >= HID_KEY_MOUSE_UP && dmk_key <= HID_KEY_MOUSE_ACCEL2)
        return to_via_mouse_keycode((uint8_t)dmk_key);
#endif
    return (dmk_key <= 0xFF) ? (uint16_t)dmk_key : 0x0000;
}

// Helper function to map VIA 16-bit keycodes to DMK 32-bit keycodes
uint32_t from_via_keycode(uint16_t via_key) {
#ifdef HHKB_GRAVE_ESCAPE
    if (via_key == 0x7e00 || via_key == 0x7e01)
        return K_NULL;
#endif
#ifdef HHKB_GRAVE_ESCAPE
    if (via_key == 0x7c16u)
        return 0x7c16u;
#endif
    if (via_key == 0x0000)
        return K_NULL;
    if (via_key == 0x0001)
        return K_TRNS;
#ifndef NO_MIDI
    if ((via_key >= 0x7100 && via_key <= 0x71FF) || (via_key >= 0x7A00 && via_key <= 0x7AFF))
        return via_key;
#endif
#ifndef NO_GAMEPAD
    if (via_key >= 0x7200 && via_key <= 0x723F)
        return via_key;
#endif
    if (via_key >= 0x7E00 && via_key <= 0x7F3F)
        return via_key;
    if (via_key >= 0x7820 && via_key <= 0x782B)
        return K_RGB_TOGG + (via_key - 0x7820);
    if (via_key == 0x7C00 || via_key == 0x5C00)
        return K_BOOTLOADER;
    if (via_key >= 0x7700 && via_key <= 0x771F)
        return 0xC0 + (via_key - 0x7700);

    // VIA / QMK System and Consumer media keys
    switch (via_key) {
    case 0x00A5:
        return K_PWR;
    case 0x00A6:
        return K_SLEP;
    case 0x00A7:
        return K_WAKE;
    default:
        break;
    }
    if (via_key >= VIA_CONSUMER_FIRST && via_key < VIA_CONSUMER_FIRST + VIA_CONSUMER_COUNT)
        return DMK_CONSUMER | via_consumer_usage[via_key - VIA_CONSUMER_FIRST];

    if ((via_key >= 0x00CD && via_key <= 0x00D5) || (via_key >= 0x00D9 && via_key <= 0x00DF))
#ifndef NO_MOUSE
        return from_via_mouse_keycode((uint8_t)via_key);
#else
        return K_NULL;
#endif
    if (via_key >= 0x0002 && via_key <= 0x00FF)
        return via_key;
    if (via_key >= 0x0100 && via_key <= 0x1FFF)
        return MK(from_via_mods((via_key >> 8) & 0xFF), from_via_mouse_keycode(via_key & 0xFF));
    if (via_key >= 0x2000 && via_key <= 0x3FFF)
        return HT(MK(from_via_mods((via_key >> 8) & 0x1F), K_NULL), from_via_mouse_keycode(via_key & 0xFF));
    if (via_key >= 0x4000 && via_key <= 0x4FFF)
        return HT(MO((via_key >> 8) & 0x0F), from_via_mouse_keycode(via_key & 0xFF));

    if (via_key >= 0x52A0 && via_key <= 0x52BF)
        return OS_MOD(from_via_mods(via_key & 0x1F));
    if (via_key >= 0x5280 && via_key <= 0x529F)
        return OS_LAYER(via_key & 0x0F);

    if (via_key >= 0x5200 && via_key <= 0x521f)
        return (via_key & 31) < 16 ? TO(via_key & 15) : K_NULL;
    if (via_key >= 0x5240 && via_key <= 0x525f)
        return (via_key & 31) < 16 ? DF(via_key & 15) : K_NULL;
    // Layer Toggle
    if (via_key >= 0x5260 && via_key <= 0x527F) {
        return TG(via_key & 0x0F);
    }

    // Layer Momentary
    if (via_key >= 0x5220 && via_key <= 0x523F) {
        return MO(via_key & 0x0F);
    }

    return K_NULL;
}

#define VIAL_EEPROM_SAVE_DELAY_MS 500
static volatile bool s_eeprom_dirty = false;
static volatile TickType_t s_eeprom_dirty_time = 0;

#ifdef VIA_FULL_SETTINGS_RESET
enum {
    VIA_RESET_ARM = 37,
    VIA_RESET_EXECUTE,
    VIA_RESET_STATUS,
};
static bool s_reset_armed, s_reset_pending, s_reset_erased;
static TickType_t s_reset_requested_at;
static const char *s_reset_status = "Ready";
#ifdef HHKB_COMPACT_STORAGE
enum { VIA_RECOVERY_RETIRED = 63, VIA_RECOVERY_EXECUTE = 64 };
static bool s_reset_recovery;
extern void hhkb_enter_bank1(void);
#endif

__attribute__((weak)) bool vial_keyboard_reset_allowed(void) {
    return true;
}
static bool vial_platform_settings_reset(void);

static bool vial_settings_reset_command(const uint8_t *request, uint8_t *response) {
    bool recovery_command = false;
#ifdef HHKB_COMPACT_STORAGE
    recovery_command = request[2] == VIA_RECOVERY_EXECUTE;
    if (request[1] == 0 && request[2] == VIA_RECOVERY_RETIRED) {
        response[0] = 0xFF; // Reload via.json: the combined erase checkbox was removed.
        return true;
    }
#endif
    if (request[1] != 0 || (!recovery_command && (request[2] < VIA_RESET_ARM || request[2] > VIA_RESET_STATUS)))
        return false;

    if (request[0] == VIA_CUSTOM_GET_VALUE) {
        response[3] = request[2] == VIA_RESET_ARM && s_reset_armed;
        if (request[2] == VIA_RESET_STATUS)
            strcpy((char *)&response[3], s_reset_status);
    } else if (request[0] == VIA_CUSTOM_SET_VALUE && request[2] == VIA_RESET_ARM && request[3] <= 1 &&
               !s_reset_pending && !s_reset_erased) {
        s_reset_armed = request[3] != 0;
        s_reset_status = s_reset_armed ? "Armed" : "Ready";
    } else if (request[0] == VIA_CUSTOM_SET_VALUE && (request[2] == VIA_RESET_EXECUTE || recovery_command) &&
               request[3] == 1 && s_reset_armed && !s_reset_pending && !s_reset_erased) {
        s_reset_armed = false;
        if (vial_keyboard_reset_allowed()) {
            s_reset_pending = true;
#ifdef HHKB_COMPACT_STORAGE
            s_reset_recovery = recovery_command;
#endif
            s_reset_requested_at = xTaskGetTickCount();
            s_reset_status = recovery_command ? "Returning to Bank 1..." : "Resetting DMK...";
        } else {
            s_reset_status = "Set SW6 to OFF";
            response[0] = 0xFF;
        }
    } else {
        response[0] = 0xFF;
    }
    return true;
}
#endif

static void vial_storage_init_default(void) {
    memset(&vial_storage, 0, sizeof(vial_storage));
    vial_storage.data.magic = VIAL_EEPROM_MAGIC;
    size_t layers = keymap_layers > DYNAMIC_KEYMAP_MAX_LAYERS ? DYNAMIC_KEYMAP_MAX_LAYERS : keymap_layers;
    for (size_t l = 0; l < layers; l++) {
        for (size_t k = 0; k < NUM_KEYS; k++) {
            dynamic_keymap[l][k] = keymap[l][k];
        }
    }
#if !defined(HHKB_COMPACT_STORAGE) || (defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B))
    for (size_t l = 0; l < DYNAMIC_KEYMAP_MAX_LAYERS; l++) {
        for (size_t e = 0; e < 4; e++) {
            for (size_t d = 0; d < 2; d++) {
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
                dynamic_encoder_keymap[l][e][d] =
                    (l < layers && e < encoder_get_count()) ? encoder_keymap_get_static(l, e, d) : K_TRNS;
#else
                dynamic_encoder_keymap[l][e][d] = K_TRNS;
#endif
            }
        }
    }
#endif
}

#if defined(MCU_milandr) || defined(MCU_rp2040) || defined(MCU_rp2350) || defined(MCU_baikal) ||                       \
    defined(MCU_nrf52840)
#define VIAL_HAS_BUILTIN_STORAGE 1
#endif

#ifdef VIAL_HAS_BUILTIN_STORAGE
static void vial_load_stored_data(const vial_storage_data_t *flash_storage) {
    if (flash_storage->magic == VIAL_EEPROM_MAGIC) {
        memcpy(&vial_storage.data, flash_storage, sizeof(vial_storage_data_t));
        rgb_set_config(vial_storage.data.rgb_cfg);
    } else {
        vial_storage_init_default();
    }
}
#endif

#ifdef MCU_milandr
bool vial_platform_storage_load(void) {
    const vial_storage_data_t *flash_storage = (const vial_storage_data_t *)EEPROM_STORAGE_ADDR;
    vial_load_stored_data(flash_storage);
    return true;
}

static __RAMFUNC void vial_eeprom_write_flash(void) {
    RST_CLK_PCLKcmd(RST_CLK_PCLK_EEPROM, ENABLE);
    EEPROM_SetLatency(EEPROM_Latency_3);
    __disable_irq();

    EEPROM_ErasePage(EEPROM_STORAGE_ADDR, EEPROM_Main_Bank_Select);
    const uint32_t *src_words = (const uint32_t *)&vial_storage.data;
    for (size_t i = 0; i < sizeof(vial_storage_data_t) / 4; i++) {
        EEPROM_ProgramWord(EEPROM_STORAGE_ADDR + (i * 4), EEPROM_Main_Bank_Select, src_words[i]);
    }
    EEPROM_UpdateDCache();
    __enable_irq();
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = VIAL_EEPROM_MAGIC;
    rgb_get_config(vial_storage.data.rgb_cfg);
    if (memcmp((const void *)EEPROM_STORAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0) {
        return;
    }
    vial_eeprom_write_flash();
}
#endif

#if defined(MCU_rp2040) || defined(MCU_rp2350)
#include "hardware/flash.h"
#include "hardware/sync.h"

#include "flash_journal.h"
#include "flash_storage.h"
#if configNUMBER_OF_CORES != 1
#error "RP flash persistence needs cross-core lockout before enabling SMP"
#endif
#define FLASH_STORAGE_OFFSET DMK_FLASH_OFFSET(DMK_FLASH_SECTOR_VIAL)
#define VIAL_BANK_SIZE (DMK_FLASH_VIAL_BANK_SECTORS * FLASH_SECTOR_SIZE)
_Static_assert(sizeof(vial_storage_t) <= FLASH_SECTOR_SIZE, "Vial storage exceeds the legacy size limit");
_Static_assert(DMK_JOURNAL_PAGE == FLASH_PAGE_SIZE, "Journal page size must match flash hardware");
extern char __flash_binary_end;
static uint32_t vial_bank_offset(unsigned bank) {
    return DMK_FLASH_OFFSET(bank ? DMK_FLASH_SECTOR_VIAL_BANK1 : DMK_FLASH_SECTOR_VIAL_BANK0);
}
static bool vial_journal_erase(unsigned bank) {
    for (size_t off = 0; off < VIAL_BANK_SIZE; off += FLASH_SECTOR_SIZE) {
        uint32_t ints = save_and_disable_interrupts();
        flash_range_erase(vial_bank_offset(bank) + off, FLASH_SECTOR_SIZE);
        restore_interrupts(ints);
    }
    return true;
}
static bool vial_journal_program(unsigned bank, size_t off, const uint8_t *page) {
    uint32_t ints = save_and_disable_interrupts();
    flash_range_program(vial_bank_offset(bank) + off, page, FLASH_PAGE_SIZE);
    restore_interrupts(ints);
    return true;
}
static dmk_journal_t vial_journal(void) {
    return (dmk_journal_t){
        .bank = {(const uint8_t *)(XIP_BASE + DMK_FLASH_OFFSET(DMK_FLASH_SECTOR_VIAL_BANK0)),
                 (const uint8_t *)(XIP_BASE + DMK_FLASH_OFFSET(DMK_FLASH_SECTOR_VIAL_BANK1))},
        .bank_size = VIAL_BANK_SIZE,
        .erase = vial_journal_erase,
        .program = vial_journal_program,
    };
}
bool vial_platform_storage_load(void) {
    dmk_journal_t journal = vial_journal();
    dmk_journal_record_t record = dmk_journal_latest(&journal, sizeof(vial_storage_data_t));
#ifdef DMK_VIAL_SETTINGS
    if (!record.data) {
        const size_t legacy_size = offsetof(vial_storage_data_t, settings_magic);
        record = dmk_journal_latest(&journal, legacy_size);
        if (record.data && ((const vial_storage_data_t *)record.data)->magic == VIAL_EEPROM_MAGIC) {
            memset(&vial_storage, 0, sizeof(vial_storage));
            memcpy(&vial_storage.data, record.data, legacy_size);
            rgb_set_config(vial_storage.data.rgb_cfg);
            return true;
        }
    }
#endif
    const vial_storage_data_t *stored =
        record.data ? (const void *)record.data : (const void *)(XIP_BASE + FLASH_STORAGE_OFFSET);
    vial_load_stored_data(stored);
    return true;
}
void vial_platform_storage_save_now(void) {
    // This also protects external/custom linker scripts that omit our assertion.
    if ((uintptr_t)&__flash_binary_end > XIP_BASE + DMK_FLASH_OFFSET(DMK_FLASH_RESERVED_SECTORS))
        return;
    vial_storage.data.magic = VIAL_EEPROM_MAGIC;
    rgb_get_config(vial_storage.data.rgb_cfg);
    dmk_journal_t journal = vial_journal();
    (void)dmk_journal_save(&journal, &vial_storage.data, sizeof(vial_storage_data_t));
}
#endif

#if defined(MCU_baikal)
#include "bmcu_cru.h"
#include "bmcu_eflash.h"

// eFlash layout on Baikal BE-U1000:
// 256 KB total (0xA0000000 - 0xA003FFFF).
// TinyUF2 bootloader is at 0xA0000000 - 0xA0003FFF (16 KB).
// Application Flash is at 0xA0004000 - 0xA003FFFF (240 KB).
// We reserve the top 4 KB block (0xA003F000 - 0xA003FFFF) for non-volatile Vial/RGB config.
#define BAIKAL_FLASH_STORAGE_ADDR 0xA003F000UL

bool vial_platform_storage_load(void) {
    const vial_storage_data_t *flash_storage = (const vial_storage_data_t *)BAIKAL_FLASH_STORAGE_ADDR;
    vial_load_stored_data(flash_storage);
    return true;
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = VIAL_EEPROM_MAGIC;
    rgb_get_config(vial_storage.data.rgb_cfg);
    if (memcmp((const void *)BAIKAL_FLASH_STORAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0) {
        return;
    }

    CRU_Clocks_TypeDef cru_clocks;
    CRU_GetSystemClocksFreq(&cru_clocks);
    uint32_t cpu_freq = cru_clocks.CCLK_Frequency ? cru_clocks.CCLK_Frequency : 200000000;
    EFLASH_Init(cpu_freq);

    taskENTER_CRITICAL();
    // Erase the 4 sectors (1024 bytes each = 4096 bytes block)
    for (uint32_t addr = BAIKAL_FLASH_STORAGE_ADDR; addr < BAIKAL_FLASH_STORAGE_ADDR + 4096;
         addr += EFLASH_SECTOR_SIZE) {
        EFLASH_EraseSector(addr, EFLASH_MAIN_ARRAY);
    }

    const uint32_t *src_words = (const uint32_t *)&vial_storage.data;
    size_t word_count = sizeof(vial_storage_data_t) / 4;
    for (size_t i = 0; i < word_count; i++) {
        EFLASH_ProgramWord(BAIKAL_FLASH_STORAGE_ADDR + (i * 4), src_words[i], EFLASH_MAIN_ARRAY);
    }
    taskEXIT_CRITICAL();
}
#endif

#if defined(MCU_nrf52840)
#include "nrf_nvmc.h"

// Flash layout on nRF52840 (1 MB total: 0x00000000 - 0x00100000, 4 KB page size):
// SoftDevice / MBR: 0x00000000 - 0x00026000
// Application: 0x00026000 - 0x000E0000
// Bootloader + Bootloader settings: top pages (0x000F4000 - 0x00100000)
// Reserved page for Vial / RGB persistent storage: 0x000EE000 (1 page = 4096 bytes)
#define NRF_FLASH_STORAGE_PAGE_ADDR 0x000EE000UL

bool vial_platform_storage_load(void) {
    const vial_storage_data_t *flash_storage = (const vial_storage_data_t *)NRF_FLASH_STORAGE_PAGE_ADDR;
    vial_load_stored_data(flash_storage);
    return true;
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = VIAL_EEPROM_MAGIC;
    rgb_get_config(vial_storage.data.rgb_cfg);
    if (memcmp((const void *)NRF_FLASH_STORAGE_PAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0) {
        return;
    }

    taskENTER_CRITICAL();
    nrf_nvmc_page_erase(NRF_FLASH_STORAGE_PAGE_ADDR);
    nrf_nvmc_write_words(NRF_FLASH_STORAGE_PAGE_ADDR, (const uint32_t *)&vial_storage.data,
                         sizeof(vial_storage_data_t) / 4);
    taskEXIT_CRITICAL();
}
#endif

#if __has_include("dmk_platform_vial_storage.inc")
#include "dmk_platform_vial_storage.inc"
#endif

__attribute__((weak)) void vial_keyboard_keymap_load(void) {}
__attribute__((weak)) void vial_keyboard_keymap_save(void) {}
__attribute__((weak)) void vial_keyboard_keymap_poll(void) {}

__attribute__((weak)) void vial_platform_storage_poll(void) {
    vial_keyboard_keymap_poll();
}

#ifndef VIAL_HAS_BUILTIN_STORAGE
__attribute__((weak)) bool vial_platform_storage_load(void) {
    vial_storage_init_default();
    vial_keyboard_keymap_load();
    return true;
}

__attribute__((weak)) void vial_platform_storage_save_now(void) {
    vial_keyboard_keymap_save();
}
#endif

static inline void vial_eeprom_load(void) {
    vial_platform_storage_load();
}

static inline void vial_eeprom_save_now(void) {
    vial_platform_storage_save_now();
}

__attribute__((weak)) void vial_keyboard_storage_changed(void) {}

void vial_eeprom_save(void) {
    vial_keyboard_storage_changed();
    s_eeprom_dirty_time = xTaskGetTickCount();
    s_eeprom_dirty = true;
}

__attribute__((weak)) void vial_keyboard_eeprom_task(void) {}

#if defined(VIA_FULL_SETTINGS_RESET) && __has_include("dmk_platform_vial_reset.inc")
#include "dmk_platform_vial_reset.inc"
#endif

void vial_eeprom_task(void) {
#ifdef VIA_FULL_SETTINGS_RESET
    if (s_reset_pending) {
        // Give the USB task time to deliver the button acknowledgement before erasing.
        if ((xTaskGetTickCount() - s_reset_requested_at) < pdMS_TO_TICKS(150))
            return;
        s_reset_pending = false;
        if (!vial_keyboard_reset_allowed()) {
            s_reset_status = "Set SW6 to OFF";
            return;
        }
        bool clear_settings = true;
#ifdef HHKB_COMPACT_STORAGE
        clear_settings = !s_reset_recovery;
#endif
        s_reset_erased = !clear_settings || (vial_keyboard_settings_reset() && vial_platform_settings_reset());
        s_eeprom_dirty = false;
        s_reset_status = s_reset_erased ? "Restarting..." : "Reset failed; retry";
        if (s_reset_erased && vial_keyboard_reset_allowed()) {
#ifdef HHKB_COMPACT_STORAGE
            if (s_reset_recovery)
                hhkb_enter_bank1();
#endif
            platform_system_reset();
        }
        return;
    }
    if (s_reset_erased)
        return;
#endif
    vial_keyboard_eeprom_task();
    vial_platform_storage_poll();
    if (s_eeprom_dirty) {
        TickType_t now = xTaskGetTickCount();
        if ((now - s_eeprom_dirty_time) >= pdMS_TO_TICKS(VIAL_EEPROM_SAVE_DELAY_MS)) {
            s_eeprom_dirty = false;
            vial_eeprom_save_now();
        }
    }
}

// Boards with incremental EEPROM writers can request their own service cadence.
// The conservative default preserves third-party hooks that need frequent polls.
__attribute__((weak)) bool vial_keyboard_eeprom_busy(void) {
    return true;
}
TickType_t vial_eeprom_poll_interval(void) {
#ifdef VIA_FULL_SETTINGS_RESET
    if (s_reset_pending)
        return pdMS_TO_TICKS(2);
#endif
    return pdMS_TO_TICKS(s_eeprom_dirty || vial_keyboard_eeprom_busy() ? 2 : 1000);
}

void vial_init(void) {
    s_eeprom_dirty = false;
    vial_eeprom_load();
}

__attribute__((weak)) bool via_custom_value_command_kb(uint8_t const *request, uint8_t *response) {
    (void)request;
    (void)response;
    return false;
}

#ifdef DMK_VIAL_SETTINGS
#define VIAL_SETTINGS_MAGIC UINT32_C(0x51534D31)

static uint16_t vial_settings_default(uint16_t id) {
    switch (id) {
#ifndef NO_COMBOS
    case VIAL_QS_COMBO_TERM: return COMBO_TERM_MS;
#endif
#ifndef NO_ONESHOT
    case VIAL_QS_ONESHOT_TIMEOUT: return ONESHOT_TIMEOUT;
#endif
#ifndef NO_HOLD_TAP
    case VIAL_QS_TAPPING_TERM: return TAPPING_TERM_DEFAULT;
    case VIAL_QS_PERMISSIVE_HOLD: return DMK_PERMISSIVE_HOLD_ENABLED;
    case VIAL_QS_QUICK_TAP_TERM: return QUICK_TAP_TERM;
#endif
#ifndef NO_MOUSE
    case VIAL_QS_MOUSE_DELAY: return MOUSEKEY_DELAY;
    case VIAL_QS_MOUSE_INTERVAL: return MOUSEKEY_INTERVAL;
    case VIAL_QS_MOUSE_MOVE_DELTA: return 1;
    case VIAL_QS_MOUSE_MAX_SPEED: return MOUSEKEY_MAX_SPEED;
    case VIAL_QS_MOUSE_TIME_TO_MAX: return (MOUSEKEY_TIME_TO_MAX + MOUSEKEY_INTERVAL - 1) / MOUSEKEY_INTERVAL;
    case VIAL_QS_MOUSE_WHEEL_DELAY:
    case VIAL_QS_MOUSE_WHEEL_INTERVAL: return MOUSEKEY_SCROLL_DELAY;
    case VIAL_QS_MOUSE_WHEEL_MAX_SPEED:
    case VIAL_QS_MOUSE_WHEEL_TIME_TO_MAX: return 1;
#endif
    case VIAL_QS_TAP_CODE_DELAY: return 10;
    default: return UINT16_MAX;
    }
}

uint16_t vial_settings_value(uint8_t id, uint16_t fallback) {
    if (vial_storage.data.settings_magic != VIAL_SETTINGS_MAGIC)
        return fallback;
    uint16_t encoded = vial_storage.data.settings[id];
    return encoded ? encoded - 1 : fallback;
}

static void vial_settings_reset(void) {
    memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
    vial_storage.data.settings_magic = VIAL_SETTINGS_MAGIC;
}

static void vial_settings_command(const uint8_t *request, uint8_t *response) {
    uint16_t id = request[2] | ((uint16_t)request[3] << 8);
    if (request[1] == VIAL_SETTINGS_QUERY) {
        memset(response, 0xFF, 32);
        unsigned offset = 0;
        while (id < VIAL_QS_QUICK_TAP_TERM && offset < 32) {
            if (vial_settings_default(++id) != UINT16_MAX) {
                response[offset] = (uint8_t)id;
                response[offset + 1] = id >> 8;
                offset += 2;
            }
        }
        return;
    }
    if (request[1] == VIAL_SETTINGS_RESET) {
        vial_settings_reset();
        vial_eeprom_save();
        return;
    }
    uint16_t fallback = vial_settings_default(id);
    response[0] = 0xFF;
    if (fallback == UINT16_MAX)
        return;
    if (request[1] == VIAL_SETTINGS_GET) {
        uint16_t value = vial_settings_value(id, fallback);
        response[0] = 0;
        response[1] = (uint8_t)value;
        response[2] = value >> 8;
        return;
    }
    uint16_t value = request[4];
    if (id != VIAL_QS_PERMISSIVE_HOLD)
        value |= (uint16_t)request[5] << 8;
    if (value > 60000 ||
        ((id == VIAL_QS_MOUSE_TIME_TO_MAX || id == VIAL_QS_MOUSE_INTERVAL) && value > 1000) || (id == VIAL_QS_PERMISSIVE_HOLD && value > 1) ||
        ((id == VIAL_QS_MOUSE_MAX_SPEED || id == VIAL_QS_MOUSE_MOVE_DELTA ||
          id == VIAL_QS_MOUSE_WHEEL_MAX_SPEED) && (!value || value > 63)) ||
        (id == VIAL_QS_TAP_CODE_DELAY && value > UINT8_MAX) ||
        ((id == VIAL_QS_TAPPING_TERM || id == VIAL_QS_MOUSE_INTERVAL ||
          id == VIAL_QS_MOUSE_WHEEL_INTERVAL || id == VIAL_QS_MOUSE_TIME_TO_MAX ||
          id == VIAL_QS_MOUSE_WHEEL_TIME_TO_MAX) && !value))
        return;
    if (vial_storage.data.settings_magic != VIAL_SETTINGS_MAGIC)
        vial_settings_reset();
    if (vial_storage.data.settings[id] != value + 1) {
        vial_storage.data.settings[id] = value + 1;
        vial_eeprom_save();
    }
    response[0] = 0;
}
#endif

void vial_process_packet(uint8_t const *request, uint8_t *response) {
    // Fill response with request values as a default/fallback
    memcpy(response, request, 32);

    uint8_t command_id = request[0];
#ifdef VIA_FULL_SETTINGS_RESET
    if ((command_id == VIA_CUSTOM_GET_VALUE || command_id == VIA_CUSTOM_SET_VALUE) &&
        vial_settings_reset_command(request, response))
        return;
#endif
    switch (command_id) {
    case VIA_GET_PROTOCOL_VERSION: {
#if defined(VIA_PROTOCOL_VERSION)
        // Explicit protocol version override
        response[1] = (uint8_t)(((uint16_t)(VIA_PROTOCOL_VERSION) >> 8) & 0xFF);
        response[2] = (uint8_t)((uint16_t)(VIA_PROTOCOL_VERSION) & 0xFF);
#elif defined(VIA_V3) || defined(USE_VIA_V3) || (defined(VIA) && !defined(VIAL))
        // VIA v3 (Protocol 12) for usevia.app Custom UI menus
        response[1] = 0x00;
        response[2] = 0x0C;
#else
        // Default: Vial GUI compatibility (VIA Protocol 9)
        response[1] = 0x00;
        response[2] = 0x09;
#endif
        break;
    }

    case VIA_GET_KEYBOARD_VALUE: {
        uint8_t sub = request[1];
        switch (sub) {
        case VIA_SUB_UPTIME: {
            uint32_t uptime = (uint32_t)(xTaskGetTickCount() * (1000 / configTICK_RATE_HZ));
            response[2] = (uptime >> 24) & 0xFF;
            response[3] = (uptime >> 16) & 0xFF;
            response[4] = (uptime >> 8) & 0xFF;
            response[5] = uptime & 0xFF;
            break;
        }
        case VIA_SUB_LAYOUT_OPTIONS: {
            uint32_t options = 0;
#ifdef VIA_FIXED_LAYOUT_OPTIONS
            options = VIA_FIXED_LAYOUT_OPTIONS;
#elif defined(VIA_LAYOUT_OPTIONS_MASK)
            // Older saved maps leave the appended field erased.
            if (vial_storage.data.layout_options != UINT32_MAX) {
                options = vial_storage.data.layout_options & VIA_LAYOUT_OPTIONS_MASK;
            }
#endif
            response[2] = (uint8_t)(options >> 24);
            response[3] = (uint8_t)(options >> 16);
            response[4] = (uint8_t)(options >> 8);
            response[5] = (uint8_t)options;
            break;
        }
        case VIA_SUB_SWITCH_MATRIX_STATE: {
            const uint8_t col_bytes = (NUM_COLS + 7) / 8;
#if (defined(VIA_PROTOCOL_VERSION) && VIA_PROTOCOL_VERSION >= 11) ||                                                   \
    (!defined(VIA_PROTOCOL_VERSION) && (defined(VIA_V3) || defined(USE_VIA_V3) || (defined(VIA) && !defined(VIAL))))
            const uint8_t first_row = request[2];
            const uint8_t data_start = 3;
            const uint8_t data_capacity = 28;
#else
            const uint8_t first_row = 0;
            const uint8_t data_start = 2;
            const uint8_t data_capacity = 30;
#endif
            memset(&response[data_start], 0, 32 - data_start);
            uint8_t idx = data_start;
            for (unsigned row = first_row; row < NUM_ROWS && idx + col_bytes <= data_start + data_capacity; ++row) {
                uint32_t value = 0;
#ifndef VIA_MATRIX_STATE_COL
#define VIA_MATRIX_STATE_COL(row, col) (col)
#endif
                for (uint8_t c = 0; c < NUM_COLS; c++) {
                    if (matrix_is_pressed(row, c)) {
                        uint8_t out_col = (uint8_t)VIA_MATRIX_STATE_COL(row, c);
                        if (out_col < NUM_COLS) {
                            value |= (1UL << out_col);
                        }
                    }
                }
                for (int8_t b = (int8_t)col_bytes - 1; b >= 0; b--) {
                    response[idx++] = (uint8_t)((value >> (b * 8)) & 0xFF);
                }
            }
            break;
        }
        case VIA_SUB_FIRMWARE_VERSION: {
#ifndef VIA_FIRMWARE_VERSION
#define VIA_FIRMWARE_VERSION 1U
#endif
            uint32_t version = VIA_FIRMWARE_VERSION;
            response[2] = (uint8_t)(version >> 24);
            response[3] = (uint8_t)(version >> 16);
            response[4] = (uint8_t)(version >> 8);
            response[5] = (uint8_t)version;
            break;
        }
        default:
            break;
        }
        break;
    }

#if defined(VIA_FIXED_LAYOUT_OPTIONS) || defined(VIA_LAYOUT_OPTIONS_MASK)
    case VIA_SET_KEYBOARD_VALUE: {
        if (request[1] != VIA_SUB_LAYOUT_OPTIONS) {
            response[0] = 0xFF;
            break;
        }
#ifdef VIA_FIXED_LAYOUT_OPTIONS
        response[2] = (uint8_t)(VIA_FIXED_LAYOUT_OPTIONS >> 24);
        response[3] = (uint8_t)(VIA_FIXED_LAYOUT_OPTIONS >> 16);
        response[4] = (uint8_t)(VIA_FIXED_LAYOUT_OPTIONS >> 8);
        response[5] = (uint8_t)VIA_FIXED_LAYOUT_OPTIONS;
#else
        uint32_t options =
            ((uint32_t)request[2] << 24) | ((uint32_t)request[3] << 16) | ((uint32_t)request[4] << 8) | request[5];
        options &= VIA_LAYOUT_OPTIONS_MASK;
        if (vial_storage.data.layout_options != options) {
            vial_storage.data.layout_options = options;
            vial_eeprom_save();
        }
#endif
        break;
    }
#endif

    case VIA_DYNAMIC_KEYMAP_GET_LAYER_COUNT: {
        response[1] = (uint8_t)keymap_layers;
        break;
    }

#ifndef VIA_KEYMAP_COL
#define VIA_KEYMAP_COL(row, col) (col)
#endif
#define via_key_index(row, col) \
    ((uint8_t)VIA_KEYMAP_COL(row, col) < NUM_COLS ? keyboard_get_flat_key_index(row, (uint8_t)VIA_KEYMAP_COL(row, col)) : -1)

    case VIA_DYNAMIC_KEYMAP_GET_KEYCODE: {
        uint8_t layer = request[1];
        uint8_t row = request[2];
        uint8_t col = request[3];
        int16_t ki = via_key_index(row, col);
        uint16_t via_key = 0x0001; // transparent default
        if (ki >= 0 && layer < DYNAMIC_KEYMAP_MAX_LAYERS) {
            via_key = to_via_keycode(dynamic_keymap[layer][ki]);
        }
        response[4] = (via_key >> 8) & 0xFF;
        response[5] = via_key & 0xFF;
        break;
    }

    case VIA_DYNAMIC_KEYMAP_SET_KEYCODE: {
        uint8_t layer = request[1];
        uint8_t row = request[2];
        uint8_t col = request[3];
        uint16_t via_key = ((uint16_t)request[4] << 8) | request[5];
        int16_t ki = via_key_index(row, col);
        if (ki >= 0 && layer < DYNAMIC_KEYMAP_MAX_LAYERS) {
            dynamic_keymap[layer][ki] = from_via_keycode(via_key);
            vial_eeprom_save();
        }
        break;
    }

    case VIA_DYNAMIC_KEYMAP_GET_BUFFER:
    case VIA_DYNAMIC_KEYMAP_SET_BUFFER: {
        bool writing = command_id == VIA_DYNAMIC_KEYMAP_SET_BUFFER;
        uint16_t offset = ((uint16_t)request[1] << 8) | request[2];
        uint8_t size = request[3];
        if (size > 28) {
            size = 28;
        }
        uint16_t start = offset / 2;
        uint8_t count = size / 2;
        uint16_t matrix_size = (uint16_t)VIA_PROTOCOL_MATRIX_ROWS * (uint16_t)NUM_COLS;
        for (uint8_t i = 0; i < count; i++) {
            uint16_t idx = start + i;
            uint8_t layer = matrix_size ? (idx / matrix_size) : 0;
            uint16_t m_pos = matrix_size ? (idx % matrix_size) : 0;
            uint8_t row = m_pos / NUM_COLS;
            uint8_t col = m_pos % NUM_COLS;
            int16_t ki = via_key_index(row, col);
            bool valid = layer < DYNAMIC_KEYMAP_MAX_LAYERS && ki >= 0 && ki < (int16_t)NUM_KEYS;
            unsigned pos = 4 + i * 2;
            if (writing) {
                if (valid)
                    dynamic_keymap[layer][ki] = from_via_keycode(((uint16_t)request[pos] << 8) | request[pos + 1]);
            } else {
                uint16_t via_key = valid ? to_via_keycode(dynamic_keymap[layer][ki]) : 0x0001;
                response[pos] = via_key >> 8;
                response[pos + 1] = (uint8_t)via_key;
            }
        }
        if (writing)
            vial_eeprom_save();
        break;
    }

    case VIA_DYNAMIC_KEYMAP_GET_ENCODER: {
        uint8_t layer = request[1];
        uint8_t idx = request[2];
        uint8_t dir = request[3];
        uint16_t via_key = 0x0001; // transparent default
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
        if (layer < DYNAMIC_KEYMAP_MAX_LAYERS && idx < encoder_get_count() && dir < 2) {
            via_key = to_via_keycode(dynamic_encoder_keymap[layer][idx][dir]);
        }
#endif
        response[4] = (via_key >> 8) & 0xFF;
        response[5] = via_key & 0xFF;
        break;
    }

    case VIA_DYNAMIC_KEYMAP_SET_ENCODER: {
        uint8_t layer = request[1];
        uint8_t idx = request[2];
        uint8_t dir = request[3];
        uint16_t via_key = ((uint16_t)request[4] << 8) | request[5];
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
        if (layer < DYNAMIC_KEYMAP_MAX_LAYERS && idx < encoder_get_count() && dir < 2) {
            dynamic_encoder_keymap[layer][idx][dir] = from_via_keycode(via_key);
            vial_eeprom_save();
        }
#endif
        break;
    }

    case VIA_EEPROM_RESET: {
        vial_storage_init_default();
        vial_eeprom_save();
        break;
    }

    case VIA_BOOTLOADER_JUMP: {
        bootloader_jump();
        break;
    }

    case VIA_CUSTOM_GET_VALUE:
    case VIA_CUSTOM_SET_VALUE: {
        if (via_custom_value_command_kb(request, response)) {
            break;
        }

        uint8_t id = request[1];
        uint8_t value_offset;
        if (id == 2) { // VIA v3 qmk_rgblight channel
            id = request[2];
            value_offset = 3;
        } else if (id >= 0x80 && id <= 0x83) { // VIA v2 qmk_rgblight IDs
            id = id - 0x80 + 1;
            value_offset = 2;
        } else {
            break;
        }

        if (command_id == VIA_CUSTOM_GET_VALUE) {
            switch (id) {
            case 1:
                response[value_offset] = rgb_get_brightness();
                break;
            case 2:
                response[value_offset] = rgb_get_mode();
                break;
            case 3:
                response[value_offset] = rgb_get_speed();
                break;
            case 4:
                response[value_offset] = rgb_get_hue();
                response[value_offset + 1] = rgb_get_sat();
                break;
            }
        } else {
            switch (id) {
            case 1:
                rgb_set_brightness(request[value_offset]);
                break;
            case 2:
                rgb_set_mode(request[value_offset]);
                break;
            case 3:
                rgb_set_speed(request[value_offset]);
                break;
            case 4:
                rgb_set_color(request[value_offset], request[value_offset + 1]);
                break;
            }
        }
        break;
    }

    case VIA_CUSTOM_SAVE: {
        if (via_custom_value_command_kb(request, response)) {
            break;
        }
        vial_eeprom_save();
        break;
    }

    case VIA_DYNAMIC_KEYMAP_MACRO_GET_COUNT: {
        response[1] = DYNAMIC_KEYMAP_MACRO_COUNT;
        break;
    }

    case VIA_DYNAMIC_KEYMAP_MACRO_GET_BUFFER_SIZE: {
        response[1] = (DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE >> 8) & 0xFF;
        response[2] = DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE & 0xFF;
        break;
    }

    case VIA_DYNAMIC_KEYMAP_MACRO_GET_BUFFER: {
        uint16_t offset = ((uint16_t)request[1] << 8) | request[2];
        uint8_t size = request[3];
        if (size > 28) {
            size = 28;
        }
        if ((uint32_t)offset + size <= DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE) {
            memcpy(&response[4], &dynamic_macro_buffer[offset], size);
        }
        break;
    }

    case VIA_DYNAMIC_KEYMAP_MACRO_SET_BUFFER: {
        uint16_t offset = ((uint16_t)request[1] << 8) | request[2];
        uint8_t size = request[3];
        if (size > 28) {
            size = 28;
        }
        if ((uint32_t)offset + size <= DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE) {
            memcpy(&dynamic_macro_buffer[offset], &request[4], size);
            vial_eeprom_save();
        }
        break;
    }

    case VIA_DYNAMIC_KEYMAP_MACRO_RESET: {
        memset(dynamic_macro_buffer, 0, DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE);
        vial_eeprom_save();
        break;
    }

    case VIA_VIAL: {
        uint8_t vial_cmd = request[1];
        switch (vial_cmd) {
        case VIAL_GET_KEYBOARD_ID: {
            // Protocol version (4 bytes, Little Endian, e.g. v6)
            response[0] = 0x06;
            response[1] = 0x00;
            response[2] = 0x00;
            response[3] = 0x00;
            // Keyboard ID (8 bytes)
            memcpy(&response[4], vial_keyboard_id, 8);
            break;
        }

        case VIAL_GET_SIZE: {
            // Size of compressed keyboard layout JSON definition (4 bytes, Little Endian)
            uint32_t def_size = (uint32_t)vial_keyboard_def_size;
            response[0] = def_size & 0xFF;
            response[1] = (def_size >> 8) & 0xFF;
            response[2] = (def_size >> 16) & 0xFF;
            response[3] = (def_size >> 24) & 0xFF;
            break;
        }

        case VIAL_GET_KEYBOARD_DEF: {
            uint16_t page = ((uint16_t)request[3] << 8) | request[2]; // Little Endian
            size_t start = (size_t)page * 32;
            size_t bytes_to_copy = 32;

            memset(response, 0xFF, 32);
            if (start < vial_keyboard_def_size) {
                if (start + bytes_to_copy > vial_keyboard_def_size) {
                    bytes_to_copy = vial_keyboard_def_size - start;
                }
                memcpy(response, &vial_keyboard_def[start], bytes_to_copy);
            }
            break;
        }

        case VIAL_SETTINGS_QUERY:
        case VIAL_SETTINGS_GET:
        case VIAL_SETTINGS_SET:
        case VIAL_SETTINGS_RESET:
#ifdef DMK_VIAL_SETTINGS
            vial_settings_command(request, response);
            break;
#endif
        case VIAL_LOCK:
            memset(response, 0xFF, 32);
            break;

        case VIAL_GET_UNLOCK_STATUS:
        case VIAL_UNLOCK_START:
        case VIAL_UNLOCK_POLL:
            memset(response, 0xFF, 32);
            response[0] = 1;
            response[1] = 0;
            if (vial_cmd == VIAL_UNLOCK_POLL)
                response[2] = 0;
            break;

        case VIAL_DYNAMIC_ENTRY_OP: {
            uint8_t op = request[2];
            memset(response, 0x00, 32);
            if (op == 0) {                        // DynamicVialGetNumberOfEntries
                response[0] = 0;                  // Tap dance entries
                response[1] = VIAL_COMBO_ENTRIES; // Combo entries
                response[2] = 0;                  // Key override entries
                response[3] = 0;                  // Alt repeat key entries
            } else if (op == 3) {                 // dynamic_vial_combo_get
                uint8_t idx = request[3];
                response[0] = (idx < VIAL_COMBO_ENTRIES) ? 0 : 1;
                if (idx < VIAL_COMBO_ENTRIES) {
                    const uint8_t *src = (const uint8_t *)&vial_combos[idx];
                    for (size_t i = 0; i < sizeof(vial_combo_entry_t); i++) {
                        response[1 + i] = src[i];
                    }
                }
            } else if (op == 4) { // dynamic_vial_combo_set
                uint8_t idx = request[3];
                response[0] = (idx < VIAL_COMBO_ENTRIES) ? 0 : 1;
                if (idx < VIAL_COMBO_ENTRIES) {
                    uint8_t *dst = (uint8_t *)&vial_combos[idx];
                    for (size_t i = 0; i < sizeof(vial_combo_entry_t); i++) {
                        dst[i] = request[4 + i];
                    }
                    vial_eeprom_save();
                }
            } else {
                memset(response, 0xFF, 32);
            }
            break;
        }

        case VIAL_GET_ENCODER: {
            uint8_t layer = request[2];
            uint8_t idx = request[3];
            uint16_t kc1 = 0x0001; // transparent default
            uint16_t kc2 = 0x0001;
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
            if (layer < DYNAMIC_KEYMAP_MAX_LAYERS && idx < encoder_get_count()) {
                kc1 = to_via_keycode(dynamic_encoder_keymap[layer][idx][0]);
                kc2 = to_via_keycode(dynamic_encoder_keymap[layer][idx][1]);
            }
#endif
            response[0] = (kc1 >> 8) & 0xFF;
            response[1] = kc1 & 0xFF;
            response[2] = (kc2 >> 8) & 0xFF;
            response[3] = kc2 & 0xFF;
            break;
        }

        case VIAL_SET_ENCODER: {
            uint8_t layer = request[2];
            uint8_t idx = request[3];
            uint8_t dir = request[4];
            uint16_t via_key = ((uint16_t)request[5] << 8) | request[6];
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
            if (layer < DYNAMIC_KEYMAP_MAX_LAYERS && idx < encoder_get_count() && dir < 2) {
                dynamic_encoder_keymap[layer][idx][dir] = from_via_keycode(via_key);
                vial_eeprom_save();
            }
#endif
            break;
        }

        default:
            // Return unhandled response (filled with 0xFF in QMK/Vial)
            memset(response, 0xFF, 32);
            break;
        }
        break;
    }

    default:
        response[0] = 0xFF; // Unhandled command
        break;
    }
}

static uint16_t ascii_to_keycode(char c, bool *shift) {
    *shift = false;
    if (c >= 'a' && c <= 'z')
        return (c - 'a' + 0x04);
    if (c >= 'A' && c <= 'Z') {
        *shift = true;
        return (c - 'A' + 0x04);
    }
    if (c >= '1' && c <= '9')
        return (c - '1' + 0x1E);
    if (c == '0')
        return 0x27;

    static const struct {
        char c;
        uint8_t kc;
        bool s;
    } tbl[] = {{' ', 0x2C, 0},  {'\n', 0x28, 0}, {'\t', 0x2B, 0}, {'-', 0x2D, 0}, {'_', 0x2D, 1},
               {'=', 0x2E, 0},  {'+', 0x2E, 1},  {'[', 0x2F, 0},  {'{', 0x2F, 1}, {']', 0x30, 0},
               {'}', 0x30, 1},  {'\\', 0x31, 0}, {'|', 0x31, 1},  {';', 0x33, 0}, {':', 0x33, 1},
               {'\'', 0x34, 0}, {'"', 0x34, 1},  {'`', 0x35, 0},  {'~', 0x35, 1}, {',', 0x36, 0},
               {'<', 0x36, 1},  {'.', 0x37, 0},  {'>', 0x37, 1},  {'/', 0x38, 0}, {'?', 0x38, 1}};
    for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
        if (tbl[i].c == c) {
            *shift = tbl[i].s;
            return tbl[i].kc;
        }
    }
    return 0;
}

static void send_event(uint16_t kc, bool pressed) {
    keyboard_send_key(kc, pressed);
}

typedef struct {
    uint16_t kc;
    uint8_t pressed;
    uint8_t delay_ms;
} vial_macro_uop_t;

static uint16_t s_macro_offset = DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE;
static TickType_t s_macro_deadline = 0;
static vial_macro_uop_t s_uops[4];
static uint8_t s_uop_head = 0;
static uint8_t s_uop_count = 0;

static void push_uop(uint16_t kc, uint8_t pressed, uint8_t delay_ms) {
    if (s_uop_count < 4) {
        s_uops[s_uop_count++] = (vial_macro_uop_t){.kc = kc, .pressed = pressed, .delay_ms = delay_ms};
    }
}

static void queue_tap_key(uint16_t kc) {
    uint8_t delay = VIAL_SETTINGS_VALUE(VIAL_QS_TAP_CODE_DELAY, 10);
    push_uop(kc, 1, delay);
    push_uop(kc, 0, delay);
}

static void queue_ascii(char c) {
    bool shift = false;
    uint16_t kc = ascii_to_keycode(c, &shift);
    if (kc) {
        if (shift) {
            push_uop(0xE1, 1, 5);
        }
        queue_tap_key(kc);
        if (shift) {
            push_uop(0xE1, 0, 5);
        }
    }
}

bool vial_macro_has_active(void) {
    return (s_uop_head < s_uop_count) ||
           (s_macro_offset < DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE && dynamic_macro_buffer[s_macro_offset] != 0) ||
           (s_macro_deadline != 0);
}

TickType_t vial_macro_check_timeouts(TickType_t now) {
    if (s_macro_deadline != 0) {
        if ((int32_t)(now - s_macro_deadline) < 0) {
            return (s_macro_deadline - now);
        }
        s_macro_deadline = 0;
    }

    const uint16_t end = DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE;
    while (s_uop_head < s_uop_count || (s_macro_offset < end && dynamic_macro_buffer[s_macro_offset] != 0)) {
        if (s_uop_head < s_uop_count) {
            vial_macro_uop_t uop = s_uops[s_uop_head++];
            if (s_uop_head >= s_uop_count) {
                s_uop_head = 0;
                s_uop_count = 0;
            }
            send_event(uop.kc, uop.pressed != 0);
            if (uop.delay_ms > 0) {
                TickType_t ticks = pdMS_TO_TICKS(uop.delay_ms);
                if (ticks == 0) {
                    ticks = 1;
                }
                s_macro_deadline = now + ticks;
                return ticks;
            }
            continue;
        }

        uint8_t c = dynamic_macro_buffer[s_macro_offset++];
        if (c == 0) {
            s_macro_offset = end;
            break;
        }

        if (c == 1) { // SS_QMK_PREFIX
            if (s_macro_offset >= end) {
                s_macro_offset = end;
                break;
            }
            uint8_t action = dynamic_macro_buffer[s_macro_offset++];
            if (action == 0) {
                s_macro_offset = end;
                break;
            }

            if (action == 1 || action == 2 || action == 3) { // SS_TAP_CODE, SS_DOWN_CODE, SS_UP_CODE
                if (s_macro_offset >= end) {
                    s_macro_offset = end;
                    break;
                }
                uint8_t kc = dynamic_macro_buffer[s_macro_offset++];
                if (kc == 0) {
                    s_macro_offset = end;
                    break;
                }
                if (action == 1) {
                    queue_tap_key(kc);
                } else if (action == 2) {
                    send_event(kc, true);
                } else {
                    send_event(kc, false);
                }
            } else if (action == 5 || action == 6 || action == 7) { // VIAL_MACRO_EXT_TAP, DOWN, UP
                if (s_macro_offset + 1 >= end) {
                    s_macro_offset = end;
                    break;
                }
                uint16_t kc =
                    dynamic_macro_buffer[s_macro_offset] | ((uint16_t)dynamic_macro_buffer[s_macro_offset + 1] << 8);
                s_macro_offset += 2;
                if (kc > 0xFF00) {
                    kc = (kc & 0xFF) << 8;
                }
                if (action == 5) {
                    queue_tap_key(kc);
                } else if (action == 6) {
                    send_event(kc, true);
                } else {
                    send_event(kc, false);
                }
            } else if (action == 4) { // SS_DELAY_CODE
                if (s_macro_offset + 1 >= end) {
                    s_macro_offset = end;
                    break;
                }
                uint8_t d0 = dynamic_macro_buffer[s_macro_offset++];
                uint8_t d1 = dynamic_macro_buffer[s_macro_offset++];
                if (d0 == 0 || d1 == 0) {
                    s_macro_offset = end;
                    break;
                }
                uint32_t ms = (uint32_t)(d0 - 1) + (uint32_t)(d1 - 1) * 255u;
                if (ms > 0) {
                    TickType_t ticks = pdMS_TO_TICKS(ms);
                    if (ticks == 0) {
                        ticks = 1;
                    }
                    s_macro_deadline = now + ticks;
                    return ticks;
                }
            }
        } else {
            queue_ascii((char)c);
        }
    }

    s_macro_offset = end;
    return portMAX_DELAY;
}

void vial_macro_send(uint8_t id) {
    if (id >= DYNAMIC_KEYMAP_MACRO_COUNT) {
        return;
    }

    while (s_uop_head < s_uop_count) {
        vial_macro_uop_t uop = s_uops[s_uop_head++];
        if (!uop.pressed) {
            send_event(uop.kc, false);
        }
    }
    s_uop_head = 0;
    s_uop_count = 0;
    s_macro_deadline = 0;

    uint16_t offset = 0;
    const uint16_t end = DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE;
    while (id > 0) {
        if (offset >= end) {
            s_macro_offset = end;
            return;
        }
        if (dynamic_macro_buffer[offset] == 0) {
            --id;
        }
        ++offset;
    }

    if (offset >= end || dynamic_macro_buffer[offset] == 0) {
        s_macro_offset = end;
        return;
    }

    s_macro_offset = offset;
    vial_macro_check_timeouts(xTaskGetTickCount());
}

#endif // VIAL
