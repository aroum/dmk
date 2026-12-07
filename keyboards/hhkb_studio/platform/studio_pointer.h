#pragma once

#include <stdbool.h>
#include <stdint.h>

#define STUDIO_PAD_FRAME_SIZE 7

// Virtual matrix slot for the pointing-stick press (tap-to-click). The stick
// reports its press in the PS/2 button bits; it is injected here as a synthetic
// key so it can be remapped through the normal VIA/VIAL dynamic keymap.
#define STUDIO_STICK_CLICK_ROW 5
#define STUDIO_STICK_CLICK_COL 7

bool studio_ps2_byte(uint16_t frame, uint8_t *byte);
bool studio_ps2_motion(const uint8_t packet[3], int16_t *x, int16_t *y);
int16_t studio_pad_step(const uint8_t frame[STUDIO_PAD_FRAME_SIZE]);
void studio_pointing_motion(int16_t x, int16_t y);
void studio_pointing_scroll(int16_t wheel, int16_t pan);
void studio_pointing_button(bool pressed);
void studio_pointer_set_speed(uint8_t speed);
uint8_t studio_pointer_get_speed(void);
void studio_ps2_start(void);
void studio_pads_start(void);
