#pragma once

#include "config.h"
#include "FreeRTOS.h"
#include <stdbool.h>
#include <stdint.h>

#define HHKB_REPEAT_VIA_FIRST 73
#define HHKB_REPEAT_VIA_LAST 78

#define HHKB_REPEAT_ENABLED 1U
#define HHKB_REPEAT_MIN_DEPTH 50U
#define HHKB_REPEAT_DEPTH_SHIFT 4U
#define HHKB_REPEAT_DEPTH_MASK 63U
#define HHKB_REPEAT_HYSTERESIS 3U

extern volatile uint16_t hhkb_repeat_config;
extern volatile uint8_t hhkb_repeat_depth[MATRIX_ROWS][MATRIX_COLS];

uint16_t hhkb_repeat_save(void);
void hhkb_repeat_load(uint16_t config);
bool hhkb_repeat_via(uint8_t op, uint8_t id, uint8_t value, uint8_t *reply);
void hhkb_repeat_key(uint8_t row, uint8_t col, uint32_t key, bool pressed);
TickType_t hhkb_repeat_tick(TickType_t now);
