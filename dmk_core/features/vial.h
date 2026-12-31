#ifndef __VIAL_H
#define __VIAL_H

#include "FreeRTOS.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Dynamic keymap array that can be edited at runtime
#include "vial_settings.h"
#ifndef DYNAMIC_KEYMAP_MAX_LAYERS
#define DYNAMIC_KEYMAP_MAX_LAYERS 8
#endif

#ifdef VIAL
#ifndef VIAL_COMBO_ENTRIES
#define VIAL_COMBO_ENTRIES 8
#endif
#ifndef DYNAMIC_KEYMAP_MACRO_COUNT
#define DYNAMIC_KEYMAP_MACRO_COUNT 16
#endif
#ifndef DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE
#define DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE 2048
#endif

typedef struct {
    uint16_t input[4];
    uint16_t output;
} vial_combo_entry_t;

#define VIAL_COMBO_SCOPE_MAGIC UINT32_C(0x434b4d44)
#define VIAL_COMBO_MATRIX 0x80u
#define VIAL_COMBO_LAYER_MASK 0x7fu

typedef struct {
    uint32_t magic;
    uint32_t keymap[DYNAMIC_KEYMAP_MAX_LAYERS][NUM_KEYS];
#if !defined(HHKB_COMPACT_STORAGE) || (defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B))
    uint32_t encoder_keymap[DYNAMIC_KEYMAP_MAX_LAYERS][4][2];
#endif
    uint8_t rgb_cfg[8];
    uint8_t macro_buffer[DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE];
    vial_combo_entry_t combos[VIAL_COMBO_ENTRIES];
#ifdef VIA_LAYOUT_OPTIONS_MASK
    uint32_t layout_options;
#endif
#ifdef DMK_VIAL_SETTINGS
    uint32_t settings_magic;
#ifndef DMK_VIAL_SETTINGS_COUNT
#define DMK_VIAL_SETTINGS_COUNT 26
#endif
    uint16_t settings[DMK_VIAL_SETTINGS_COUNT];
#endif
#ifdef HHKB_STUDIO_KEY_OVERRIDES
    uint32_t key_overrides_magic;
    hhkb_key_override_t key_overrides[HHKB_KEY_OVERRIDE_COUNT];
#endif
    uint32_t combo_scope_magic;
    uint8_t combo_layers[VIAL_COMBO_ENTRIES]; /* High bit: matrix triggers. Low bits: layer + 1, or 0 for all. */
} vial_storage_data_t;

#ifdef VIA_FULL_SETTINGS_RESET
bool vial_keyboard_settings_reset(void);
#endif

typedef union {
    vial_storage_data_t data;
#ifndef HHKB_COMPACT_STORAGE
    uint8_t padding[((sizeof(vial_storage_data_t) + 255) / 256) * 256];
#endif
} vial_storage_t;

extern vial_storage_t vial_storage;

#define dynamic_keymap (vial_storage.data.keymap)
#define dynamic_encoder_keymap (vial_storage.data.encoder_keymap)
#define dynamic_macro_buffer (vial_storage.data.macro_buffer)
#define vial_combos (vial_storage.data.combos)

static inline uint8_t vial_combo_scope(unsigned slot) {
    return vial_storage.data.combo_scope_magic == VIAL_COMBO_SCOPE_MAGIC ? vial_storage.data.combo_layers[slot] : 0;
}

static inline uint16_t vial_combo_matrix_key(uint8_t row, uint8_t col) {
    return (uint16_t)(((uint16_t)row << 8) + col + 1);
}

uint32_t vial_eeprom_magic(void);
void vial_storage_init_default(void);
void vial_load_stored_data(const vial_storage_data_t *flash_storage);
#endif

bool via_to_keycode_kb(uint32_t dmk_key, uint16_t *out);
bool via_from_keycode_kb(uint16_t via_key, uint32_t *out);
uint16_t to_via_keycode(uint32_t dmk_key);
uint32_t from_via_keycode(uint16_t via_key);

/**
 * @brief Initialize the dynamic keymap by copying the compile-time keymap to RAM.
 */
void vial_init(void);

/**
 * @brief Process an incoming 32-byte VIA/Vial request packet and generate a 32-byte response.
 * @param request Pointer to the 32-byte incoming buffer.
 * @param response Pointer to the 32-byte outgoing buffer.
 */
void vial_process_packet(uint8_t const *request, uint8_t *response);
void vial_eeprom_task(void);
TickType_t vial_eeprom_poll_interval(void);
void vial_eeprom_save(void);
bool vial_platform_storage_load(void);
void vial_platform_storage_save_now(void);
void vial_platform_storage_poll(void);
void vial_macro_send(uint8_t id);
bool vial_macro_has_active(void);
TickType_t vial_macro_check_timeouts(TickType_t now);

#ifdef __cplusplus
}
#endif

#endif // __VIAL_H
