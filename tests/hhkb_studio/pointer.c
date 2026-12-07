#include <assert.h>

#include "FreeRTOS.h"
#include "studio_pointer.h"

void keyboard_platform_init(void);
void keyboard_platform_tick(TickType_t now);

static unsigned initialized;
static int8_t x_report, y_report, wheel_report, pan_report;

void studio_ps2_start(void) { ++initialized; }
void studio_pads_start(void) { ++initialized; }
void studio_radio_start(void) { ++initialized; }

void mouse_move(int8_t x, int8_t y) {
    x_report = x;
    y_report = y;
}

void mouse_scroll(int8_t wheel, int8_t pan) {
    wheel_report = wheel;
    pan_report = pan;
}

// Stick-click injection mocks: verify the PS/2 button maps to the virtual
// matrix slot and flows through process_key_event.
static uint32_t last_injected_key;
static bool last_injected_pressed;

uint32_t keyboard_resolve_pressed_key(uint8_t row, uint8_t col) {
    assert(row == STUDIO_STICK_CLICK_ROW && col == STUDIO_STICK_CLICK_COL);
    return 0x12345678; // sentinel resolved keycode
}

void process_key_event(uint8_t row, uint8_t col, uint32_t key, bool pressed) {
    (void)row;
    (void)col;
    last_injected_key = key;
    last_injected_pressed = pressed;
}

static void test_ps2(void) {
    for (unsigned value = 0; value <= UINT8_MAX; ++value) {
        const unsigned parity = !__builtin_parity(value);
        const uint16_t frame = 0x400U | (parity << 9) | (value << 1);
        uint8_t byte;
        assert(studio_ps2_byte(frame, &byte) && byte == value);
        assert(!studio_ps2_byte(frame ^ 0x200U, &byte));
        assert(!studio_ps2_byte(frame ^ 0x400U, &byte));
        assert(!studio_ps2_byte(frame | 1U, &byte));
    }

    int16_t x, y;
    assert(studio_ps2_motion((uint8_t[]){0x08, 220, 15}, &x, &y) && x == -220 && y == 15);
    assert(studio_ps2_motion((uint8_t[]){0x38, 156, 0}, &x, &y) && x == 100 && y == -256);
    assert(!studio_ps2_motion((uint8_t[]){0xC8, 0, 0}, &x, &y));
    assert(!studio_ps2_motion((uint8_t[]){0x00, 0x08, 0x08}, &x, &y));
}

static void test_pads(void) {
    uint8_t frame[STUDIO_PAD_FRAME_SIZE] = {0x06, 4, 0, 20, 0, 3, 0};
    assert(studio_pad_step(frame) == 3);
    frame[1] = 2;
    assert(studio_pad_step(frame) == 3);
    frame[1] = 3;
    assert(studio_pad_step(frame) == 0);
    frame[5] = frame[6] = 0xFF;
    assert(studio_pad_step(frame) == -1);
    frame[2] = 0xFF;
    assert(studio_pad_step(frame) == 0);
    frame[2] = 0;
    frame[0] = 0x07;
    assert(studio_pad_step(frame) == 0);
    frame[0] = 0x05;
    assert(studio_pad_step(frame) == -1);
    frame[5] = 0x80; // Out of range for the stock scale.
    assert(studio_pad_step(frame) == 0);
}

static void test_dispatch(void) {
    keyboard_platform_init();
    assert(initialized == 3);
    studio_pointing_motion(200, -100);
    studio_pointing_motion(-30, -50);
    studio_pointing_scroll(1, 0);
    studio_pointing_scroll(0, -1);
    keyboard_platform_tick(0);
    assert(x_report == 127 && y_report == -127);
    assert(wheel_report == 1 && pan_report == -1);
    keyboard_platform_tick(4);
    assert(x_report == 43 && y_report == -23);
}

static void test_stick_click(void) {
    last_injected_key = 0;
    last_injected_pressed = false;

    studio_pointing_button(true);
    keyboard_platform_tick(0);
    assert(last_injected_key == 0x12345678 && last_injected_pressed);

    studio_pointing_button(false);
    keyboard_platform_tick(0);
    assert(last_injected_key == 0x12345678 && !last_injected_pressed);
}

int main(void) {
    test_ps2();
    test_pads();
    test_dispatch();
    test_stick_click();
}
