#pragma once

#include <stdbool.h>
#include <stdint.h>

#define STUDIO_PAD_FRAME_SIZE 7

bool studio_ps2_byte(uint16_t frame, uint8_t *byte);
bool studio_ps2_motion(const uint8_t packet[3], int16_t *x, int16_t *y);
int16_t studio_pad_step(const uint8_t frame[STUDIO_PAD_FRAME_SIZE]);
void studio_pointing_motion(int16_t x, int16_t y);
void studio_pointing_scroll(int16_t wheel, int16_t pan);
void studio_ps2_start(void);
void studio_pads_start(void);
