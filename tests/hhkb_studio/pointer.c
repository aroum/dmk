#include <assert.h>

#include "FreeRTOS.h"
#include "studio_pointer.h"

void keyboard_platform_init(void);
void keyboard_platform_tick(TickType_t now);

static unsigned initialized;
static int8_t x_report, y_report;

void studio_ps2_start(void) { ++initialized; }
void studio_pads_start(void) { ++initialized; }
void studio_radio_start(void) { ++initialized; }
void studio_led_init(void) { ++initialized; }
void studio_power_tick(void) {}

void mouse_move(int8_t x, int8_t y) {
    x_report = x;
    y_report = y;
}

// Synthetic-key injection mocks: verify each virtual slot resolves through
// keyboard_resolve_pressed_key and flows through process_key_event.
static uint32_t last_injected_key;
static bool last_injected_pressed;
static unsigned injected_count;

uint32_t keyboard_resolve_pressed_key(uint8_t row, uint8_t col) {
    (void)row;
    (void)col;
    return 0x1000U | ((uint32_t)row << 4) | col; // distinct sentinel per slot
}

void process_key_event(uint8_t row, uint8_t col, uint32_t key, bool pressed) {
    (void)row;
    (void)col;
    last_injected_key = key;
    last_injected_pressed = pressed;
    ++injected_count;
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
    assert(initialized == 4);
    studio_pointing_motion(200, -100);
    studio_pointing_motion(-30, -50);
    keyboard_platform_tick(0);
    assert(x_report == 127 && y_report == -127);
    keyboard_platform_tick(4);
    assert(x_report == 43 && y_report == -23);
}

static void test_stick_click(void) {
    const uint32_t sentinel = 0x1000U | ((uint32_t)STUDIO_STICK_CLICK_ROW << 4) | STUDIO_STICK_CLICK_COL;
    injected_count = 0;
    last_injected_key = 0;
    last_injected_pressed = false;

    studio_pointing_button(true);
    keyboard_platform_tick(0);
    assert(last_injected_key == sentinel && last_injected_pressed);
    assert(injected_count == 1);

    studio_pointing_button(false);
    keyboard_platform_tick(0);
    assert(last_injected_key == sentinel && !last_injected_pressed);
    assert(injected_count == 2);
}

static void test_pad_scroll(void) {
    injected_count = 0;
    last_injected_key = 0;
    studio_pad_scroll_pulse(STUDIO_PAD_GESTURE_P0_UP);
    studio_pad_scroll_pulse(STUDIO_PAD_GESTURE_P2_RIGHT);
    keyboard_platform_tick(0);
    // Two pulses -> two press + two release events; last is P2_RIGHT (4,13).
    assert(injected_count == 4);
    assert(last_injected_key == (0x1000U | (4U << 4) | 13U));
}

int main(void) {
    test_ps2();
    test_pads();
    test_dispatch();
    test_stick_click();
    test_pad_scroll();
}
