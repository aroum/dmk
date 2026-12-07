#include "studio_pointer.h"

#include "studio_radio.h"

#include "FreeRTOS.h"
#include "keyboard.h"
#include "mouse.h"
#include "task.h"

bool studio_ps2_byte(uint16_t frame, uint8_t *byte) {
    // Start low, eight LSB-first data bits, odd parity, stop high.
    if ((frame & 0x401U) != 0x400U || !__builtin_parity((frame >> 1) & 0x1FFU))
        return false;
    *byte = (uint8_t)(frame >> 1);
    return true;
}

bool studio_ps2_motion(const uint8_t packet[3], int16_t *x, int16_t *y) {
    const uint8_t status = packet[0];
    if ((status & 0xC8U) != 0x08U)
        return false;
    *x = -((int16_t)packet[1] - ((status & 0x10U) ? 256 : 0));
    *y = -(((status & 0x20U) ? 256 : 0) - (int16_t)packet[2]);
    return true;
}

int16_t studio_pad_step(const uint8_t frame[STUDIO_PAD_FRAME_SIZE]) {
    // Event record 0x17..0x1D: id, direction, reserved, position, delta.
    if ((frame[0] != 0x05 && frame[0] != 0x06) || frame[2] != 0)
        return 0;

    const int16_t delta = (int16_t)(frame[5] | ((uint16_t)frame[6] << 8));
    // Stock direction base is normally two, but zero has been read on Front Left.
    const uint8_t direction = frame[1];
    if (((direction == 1 || direction == 3) && delta < 0 && delta >= -64) ||
        ((direction == 2 || direction == 4) && delta > 0 && delta <= 64))
        return delta;
    return 0;
}

static int16_t pending_x, pending_y, pending_wheel, pending_pan;

// Pointing-stick cursor speed, as a percentage (100 = 1x). Exposed through the
// VIAL custom-value protocol so DIA can adjust it at runtime.
static uint8_t pointer_speed = 100;

void studio_pointer_set_speed(uint8_t speed) {
    pointer_speed = speed;
}

uint8_t studio_pointer_get_speed(void) {
    return pointer_speed;
}

static int16_t bounded_sum(int16_t pending, int16_t change) {
    const int sum = pending + change;
    if (sum > 512)
        return 512;
    if (sum < -512)
        return -512;
    return (int16_t)sum;
}

void studio_pointing_motion(int16_t x, int16_t y) {
    x = (int16_t)((x * (int32_t)pointer_speed) / 100);
    y = (int16_t)((y * (int32_t)pointer_speed) / 100);
    taskENTER_CRITICAL();
    pending_x = bounded_sum(pending_x, x);
    pending_y = bounded_sum(pending_y, y);
    taskEXIT_CRITICAL();
}

void studio_pointing_scroll(int16_t wheel, int16_t pan) {
    taskENTER_CRITICAL();
    pending_wheel = bounded_sum(pending_wheel, wheel);
    pending_pan = bounded_sum(pending_pan, pan);
    taskEXIT_CRITICAL();
}

static volatile bool pending_stick_press;
static volatile bool pending_stick_release;
static uint32_t stick_click_key;

void studio_pointing_button(bool pressed) {
    taskENTER_CRITICAL();
    if (pressed)
        pending_stick_press = true;
    else
        pending_stick_release = true;
    taskEXIT_CRITICAL();
}

static int8_t take_delta(int16_t *pending) {
    const int8_t result = *pending > 127 ? 127 : *pending < -127 ? -127 : (int8_t)*pending;
    *pending -= result;
    return result;
}

void keyboard_platform_init(void) {
    studio_ps2_start();
    studio_pads_start();
    studio_radio_start();
}

TickType_t keyboard_platform_timeout(void) {
    return pdMS_TO_TICKS(4);
}

void keyboard_platform_tick(TickType_t now) {
    (void)now;
    // Serialize motion with the physical button events in the keyboard task.
    taskENTER_CRITICAL();
    const int8_t x = take_delta(&pending_x);
    const int8_t y = take_delta(&pending_y);
    const int8_t wheel = take_delta(&pending_wheel);
    const int8_t pan = take_delta(&pending_pan);
    const bool press = pending_stick_press;
    const bool release = pending_stick_release;
    pending_stick_press = pending_stick_release = false;
    taskEXIT_CRITICAL();
    if (x || y)
        mouse_move(x, y);
    if (wheel || pan)
        mouse_scroll(wheel, pan);
    // Inject the stick press as a synthetic key so VIA/VIAL can remap it.
    if (press) {
        stick_click_key = keyboard_resolve_pressed_key(STUDIO_STICK_CLICK_ROW, STUDIO_STICK_CLICK_COL);
        process_key_event(STUDIO_STICK_CLICK_ROW, STUDIO_STICK_CLICK_COL, stick_click_key, true);
    }
    if (release) {
        process_key_event(STUDIO_STICK_CLICK_ROW, STUDIO_STICK_CLICK_COL, stick_click_key, false);
        stick_click_key = 0;
    }
}
