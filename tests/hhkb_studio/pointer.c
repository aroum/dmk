#include <assert.h>

#include "FreeRTOS.h"
#include "mouse.h"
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

static uint8_t report_buttons;
static int8_t report_wheel, report_pan;

void mouse_report(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan) {
    (void)dx;
    (void)dy;
    report_buttons = buttons;
    report_wheel = wheel;
    report_pan = pan;
}

static uint8_t held_buttons;
static unsigned middle_click_count;

uint8_t mouse_get_buttons(void) {
    return held_buttons;
}

void mouse_button_set(uint8_t mask, bool pressed) {
    if (pressed) {
        held_buttons |= mask;
        if (mask & MOUSE_BTN_MIDDLE)
            ++middle_click_count;
    } else {
        held_buttons &= ~mask;
    }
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

static void feed(int16_t mx, int16_t my, unsigned ticks, unsigned start) {
    for (unsigned i = 0; i < ticks; ++i) {
        studio_pointing_motion(mx, my);
        keyboard_platform_tick(start + i * 4);
    }
}

static void test_scroll_axis_switch(void) {
    // One middle-button hold scrolls any direction: vertical first, then
    // horizontal, without the axis locking to the first direction.
    studio_pointer_scroll_reset();
    studio_pointer_set_scroll_speed(1000, 1000);
    studio_pointer_middle_button(true);
    report_wheel = report_pan = 0;

    feed(0, 127, 3, 0); // vertical -> wheel notch
    assert(report_wheel < 0 && report_pan == 0);
    assert((report_buttons & 4) == 0);

    report_wheel = report_pan = 0;
    feed(127, 0, 12, 12); // horizontal after the 8-tick gap -> pan notch
    assert(report_wheel == 0 && report_pan > 0);
    assert((report_buttons & 4) == 0);
    studio_pointer_middle_button(false);
}

static void test_scroll_direction_gap(void) {
    // A horizontal -> vertical switch opens a short no-report gap so the host
    // releases its scroll-axis lock before the new direction starts.
    studio_pointer_scroll_reset();
    studio_pointer_set_scroll_speed(1000, 1000);
    studio_pointer_middle_button(true);
    report_wheel = report_pan = 0;

    feed(127, 0, 3, 0); // horizontal -> pan
    assert(report_pan > 0);

    report_wheel = report_pan = 0;
    feed(0, 127, 24, 12); // vertical during the 24-tick gap: swallowed
    assert(report_wheel == 0 && report_pan == 0);

    feed(0, 127, 4, 120); // after the gap: vertical -> wheel
    assert(report_wheel < 0 && report_pan == 0);
    studio_pointer_middle_button(false);
}

static void test_scroll_idle_axis_reset(void) {
    // An idle axis's accumulator is reset each tick, so a stale fractional
    // residual from a previous direction never delays the next one.
    studio_pointer_scroll_reset();
    studio_pointer_set_scroll_speed(1000, 1000);
    studio_pointer_middle_button(true);

    // Leave a vertical residual below one notch.
    report_wheel = report_pan = 0;
    studio_pointing_motion(0, 127);
    keyboard_platform_tick(0); // y=127 -> acc_y=-127000, no notch
    assert(report_wheel == 0 && report_pan == 0);

    // Horizontal scroll resets the idle vertical accumulator and emits pan.
    feed(127, 0, 12, 4);
    assert(report_pan > 0);

    // Opposite vertical motion emits promptly (stale residual was cleared),
    // after the longer horizontal -> vertical gap.
    report_wheel = report_pan = 0;
    feed(0, -127, 24, 56); // 24-tick gap (horizontal -> vertical)
    feed(0, -127, 4, 160); // after the gap -> wheel
    assert(report_wheel > 0 && report_pan == 0);
    studio_pointer_middle_button(false);
}

static void test_scroll_diagonal(void) {
    // Diagonal stick motion emits vertical wheel and horizontal pan in the
    // same report, so both axes scroll simultaneously.
    studio_pointer_scroll_reset();
    studio_pointer_set_scroll_speed(1000, 1000);
    studio_pointer_middle_button(true);
    report_wheel = report_pan = 0;
    feed(127, 127, 3, 0);
    assert(report_wheel < 0 && report_pan > 0);
    assert((report_buttons & 4) == 0);
    studio_pointer_middle_button(false);
}

static void test_middle_button_scroll_cancel(void) {
    // While the middle button is held, moving the stick consumes it as a
    // scroll modifier: no middle click is emitted on release. A tap without
    // stick motion still emits a middle click.
    studio_pointer_scroll_reset();
    studio_pointer_set_scroll_speed(1000, 1000);
    middle_click_count = 0;

    // Press -> scroll -> release: consumed, no click.
    studio_pointer_middle_button(true);
    report_wheel = report_pan = 0;
    feed(0, 127, 3, 0); // vertical scroll marks the button as consumed
    assert(report_wheel < 0);
    studio_pointer_middle_button(false);
    assert(middle_click_count == 0);

    // Press -> release without moving the stick: a middle click.
    studio_pointer_middle_button(true);
    studio_pointer_middle_button(false);
    assert(middle_click_count == 1);
}

static void test_scroll_speed(void) {
    // Must match STUDIO_SCROLL_UNITS_PER_NOTCH in studio_pointer.c.
    const int units_per_notch = 128;
    studio_pointer_scroll_reset();

    // 1x: units_per_notch raw units produce one notch (127 + 1 across two ticks).
    studio_pointer_set_scroll_speed(1000, 1000);
    studio_pointer_middle_button(true);
    report_wheel = report_pan = 0;
    studio_pointing_motion(0, units_per_notch);
    keyboard_platform_tick(0); // y=127, accumulator below one notch
    assert(report_wheel == 0 && report_pan == 0);
    keyboard_platform_tick(4); // y=1, accumulator crosses the notch
    assert(report_wheel == -1 && report_pan == 0);
    assert((report_buttons & 4) == 0); // held middle button is masked from scroll

    // 0.1x: the same raw delta is a tenth of a notch and stays unemitted.
    studio_pointer_set_scroll_speed(100, 100);
    studio_pointing_motion(0, units_per_notch);
    report_wheel = 0;
    keyboard_platform_tick(8);  // y=127 -> acc 1270 < 12800
    keyboard_platform_tick(12); // y=1   -> acc 1280 < 12800
    assert(report_wheel == 0 && report_pan == 0);
    studio_pointer_middle_button(false);
}

static void test_cursor_speed(void) {
    // Low cursor speed accumulates fractional pixels instead of dropping them.
    studio_pointer_set_speed(350);
    held_buttons = 0;
    studio_pointing_motion(10, 0);
    keyboard_platform_tick(0); // 10 * 35% = 3.5 -> 3 px, 0.5 px held
    assert(x_report == 3 && y_report == 0);
    studio_pointing_motion(10, 0);
    keyboard_platform_tick(4); // +3.5 -> 4 px, accumulator drained
    assert(x_report == 4 && y_report == 0);
    studio_pointer_set_speed(1000);
}

static void test_deadzone(void) {
    x_report = y_report = 0;
    // Stick deadzone 3.0 -> threshold 12 raw/tick (both axes).
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_X, 30);
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_Y, 30);
    studio_pointing_motion(8, 0);   // x=8 < 12 -> dropped
    keyboard_platform_tick(0);
    assert(x_report == 0 && y_report == 0);
    studio_pointing_motion(8, 8);   // both < 12 -> dropped
    keyboard_platform_tick(4);
    assert(x_report == 0 && y_report == 0);
    studio_pointing_motion(12, 0);  // x=12 >= 12 -> moves
    keyboard_platform_tick(8);
    assert(x_report == 12 && y_report == 0);

    // The stick deadzone also gates the scroll path (middle held).
    studio_pointer_middle_button(true);
    report_wheel = report_pan = 0;
    studio_pointing_motion(8, 0);   // x=8 < 12 -> dropped
    keyboard_platform_tick(12);
    assert(report_wheel == 0 && report_pan == 0);
    studio_pointer_middle_button(false);

    studio_pointer_set_deadzone(STUDIO_DZ_STICK_X, 0);
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_Y, 0);
}

static void test_slider_deadzone_raw(void) {
    // Slider deadzones (0.0-5.0) map tenths / 10 to a raw slide-unit threshold
    // and use the hardware pad -> slider mapping (0 left, 3 right,
    // 1 bottom-left, 2 bottom-right).
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_LEFT, 30);        // 3.0 -> 3
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_RIGHT, 50);       // 5.0 -> 5
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_LEFT, 25); // 2.5 -> 2
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_RIGHT, 0); // off
    assert(studio_pointer_slider_deadzone_raw(0) == 3);
    assert(studio_pointer_slider_deadzone_raw(3) == 5);
    assert(studio_pointer_slider_deadzone_raw(1) == 2);
    assert(studio_pointer_slider_deadzone_raw(2) == 0);
}

static void test_pad_scroll(void) {
    const uint8_t row =
#ifdef STUDIO_JIS
        5, first_col = 0;
#else
        4, first_col = 10;
#endif
    for (uint8_t i = 0; i < 4; ++i) {
        injected_count = 0;
        studio_pad_scroll_pulse(STUDIO_PAD_GESTURE_P1_LEFT + i);
        keyboard_platform_tick(0);
        assert(injected_count == 2);
        assert(last_injected_key == (0x1000U | (row << 4) | (first_col + i)));
    }
    injected_count = 0;
    studio_pad_scroll_pulse(STUDIO_PAD_GESTURE_P0_UP);
    keyboard_platform_tick(0);
    assert(injected_count == 2);
    assert(last_injected_key == (0x1000U | (5U << 4) | 8U));
}

int main(void) {
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_X, 0);
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_Y, 0);
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_LEFT, 0);
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_RIGHT, 0);
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_LEFT, 0);
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_RIGHT, 0); // isolate pre-deadzone tests
    test_ps2();
    test_pads();
    test_dispatch();
    test_scroll_axis_switch();
    test_scroll_direction_gap();
    test_scroll_idle_axis_reset();
    test_scroll_diagonal();
    test_middle_button_scroll_cancel();
    test_scroll_speed();
    test_cursor_speed();
    test_deadzone();
    test_slider_deadzone_raw();
    test_stick_click();
    test_pad_scroll();
}
