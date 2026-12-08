#pragma once

#include <stdbool.h>
#include <stdint.h>

#define STUDIO_PAD_FRAME_SIZE 7

// Virtual matrix slot for the pointing-stick press (tap-to-click). The stick
// reports its press in the PS/2 button bits; it is injected here as a synthetic
// key so it can be remapped through the normal VIA/VIAL dynamic keymap.
#define STUDIO_STICK_CLICK_ROW 5
#define STUDIO_STICK_CLICK_COL 7

// Gesture-pad slide directions. Each of the four pads emits slide events; each
// (pad, direction) pair is a distinct remappable virtual key. Pads 0/3 are the
// side strips (up/down); pads 1/2 are the front strips (left/right).
enum {
    STUDIO_PAD_GESTURE_P0_UP = 0,
    STUDIO_PAD_GESTURE_P0_DOWN,
    STUDIO_PAD_GESTURE_P3_UP,
    STUDIO_PAD_GESTURE_P3_DOWN,
    STUDIO_PAD_GESTURE_P1_LEFT,
    STUDIO_PAD_GESTURE_P1_RIGHT,
    STUDIO_PAD_GESTURE_P2_LEFT,
    STUDIO_PAD_GESTURE_P2_RIGHT,
    STUDIO_PAD_GESTURE_COUNT,
};

bool studio_ps2_byte(uint16_t frame, uint8_t *byte);
bool studio_ps2_motion(const uint8_t packet[3], int16_t *x, int16_t *y);
int16_t studio_pad_step(const uint8_t frame[STUDIO_PAD_FRAME_SIZE]);
void studio_pointing_motion(int16_t x, int16_t y);
void studio_pad_scroll_pulse(uint8_t gesture);
void studio_pointing_button(bool pressed);
void studio_pointer_set_speed(uint16_t speed);
uint16_t studio_pointer_get_speed(void);
void studio_pointer_set_deadzone(uint16_t deadzone);
uint16_t studio_pointer_get_deadzone(void);
void studio_pointer_set_scroll_speed(uint16_t x_speed, uint16_t y_speed);
uint16_t studio_pointer_get_scroll_x_speed(void);
uint16_t studio_pointer_get_scroll_y_speed(void);
void studio_pointer_diagnostics(uint8_t data[6]);
void studio_ps2_start(void);
void studio_pads_start(void);
