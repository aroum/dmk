#ifndef LAYERS_H
#define LAYERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Current active layer index (maintained for backward compatibility)
extern uint8_t layer;
// One Flash-resident physical-coordinate table shared by core and board modules.
extern const uint8_t keyboard_layout[][2];

// Initialize the layer subsystem and layout mapping table
void layers_init(void);

// Get the highest active layer index
uint8_t layers_get_active(void);

// Get the current 16-bit layer state bitmask
uint16_t layers_get_state(void);

// Directly set the layer state bitmask
void layers_set_state(uint16_t state);
void layers_set_default(uint8_t index);
void layers_move(uint8_t index);
uint16_t layers_get_default(void);
// Persistent bits only, excluding momentary MO/HT/One-Shot owners.
uint16_t layers_get_latched_state(void);

// Activate a layer in the bitmask
void layers_on(uint8_t layer_idx);

// Deactivate a layer in the bitmask
void layers_off(uint8_t layer_idx);

// Toggle a layer in the bitmask
void layers_toggle(uint8_t layer_idx);

// Get the total number of defined layers
uint8_t layers_get_count(void);

// Lookup keycode at (row, col) traversing active layers top-to-bottom
uint32_t layers_lookup_key(uint8_t row, uint8_t col);
uint32_t layers_lookup_key_by_index(int16_t index);

// Lookup keycode at a specific layer index
uint32_t layers_lookup_key_on_layer(uint8_t layer_idx, uint8_t row, uint8_t col);

// Get flat key index for a given (row, col) in LAYOUT, or -1 if not mapped
int16_t keyboard_get_flat_key_index(uint8_t row, uint8_t col);

#ifdef __cplusplus
}
#endif

#endif // LAYERS_H
