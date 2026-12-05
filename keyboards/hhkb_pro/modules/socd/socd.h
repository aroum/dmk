#ifndef DMK_SOCD_H
#define DMK_SOCD_H

#include "FreeRTOS.h"
#include "keys.h"
#include <stdbool.h>
#include <stdint.h>

#define SOCD_VIA_FIRST 68
#define SOCD_DELAY_MAX 31

/* Persisted bits: enabled, mode (2 bits), W/S priority, A/D priority, delay (5 bits). */
extern volatile uint16_t socd_config;

bool socd_via(uint8_t op, uint8_t id, uint8_t value, uint8_t *reply);
bool socd_process_direction(uint32_t key, bool pressed);
static inline bool socd_process_key(uint32_t key, bool pressed) {
    const uint32_t directions = (1u << K_W) | (1u << K_A) | (1u << K_S) | (1u << K_D);
    return key < 32 && (directions & (1u << key)) && socd_process_direction(key, pressed);
}
TickType_t socd_check_timeouts(TickType_t now);

#endif
