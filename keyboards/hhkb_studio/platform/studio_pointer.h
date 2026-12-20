#pragma once

#include <stdbool.h>
#include <stdint.h>

#define STUDIO_PAD_FRAME_SIZE 7

// Virtual matrix slot for the pointing-stick press (tap-to-click). The stick
// reports its press in the PS/2 button bits; it is injected here as a synthetic
// key so it can be remapped through the normal VIA/VIAL dynamic keymap.
#define STUDIO_STICK_CLICK_ROW 5
#define STUDIO_STICK_CLICK_COL 7

// Front strips use slots that are clear of physical keys on each layout.
#ifdef STUDIO_JIS
#define STUDIO_FRONT_PAD_ROW 5
#define STUDIO_FRONT_PAD_FIRST_COL 0
#else
#define STUDIO_FRONT_PAD_ROW 4
#define STUDIO_FRONT_PAD_FIRST_COL 10
#endif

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
// The pointing stick (two axes) and the four gesture-pad sliders each have an
// independent deadzone.
enum {
    STUDIO_DZ_STICK_X = 0,
    STUDIO_DZ_STICK_Y,
    STUDIO_DZ_SLIDER_LEFT,
    STUDIO_DZ_SLIDER_RIGHT,
    STUDIO_DZ_SLIDER_BOTTOM_LEFT,
    STUDIO_DZ_SLIDER_BOTTOM_RIGHT,
    STUDIO_DZ_COUNT,
};

void studio_pointer_set_deadzone(uint8_t which, uint16_t value);
uint16_t studio_pointer_get_deadzone(uint8_t which);
// Raw slide-unit threshold (0 = off) for a gesture pad (0..3).
uint8_t studio_pointer_slider_deadzone_raw(uint8_t pad);
void studio_pointer_set_scroll_speed(uint16_t x_speed, uint16_t y_speed);
uint16_t studio_pointer_get_scroll_x_speed(void);
uint16_t studio_pointer_get_scroll_y_speed(void);
void studio_pointer_scroll_reset(void);
void studio_pointer_middle_button(bool pressed);
void studio_pointer_diagnostics(uint8_t data[6]);
void studio_ps2_start(void);
void studio_pads_start(void);
void studio_pads_diagnostics(uint8_t data[4]);
