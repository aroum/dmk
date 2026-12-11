#include "studio_pointer.h"

#include "studio_led.h"
#include "studio_power.h"
#include "studio_radio.h"

#include "FreeRTOS.h"
#include "hooks.h"
#include "keyboard.h"
#include "keys.h"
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

static int16_t pending_x, pending_y;

// Pointing-stick cursor speed as a raw integer (1000 = 1x, 2000 = 2x).
// Exposed through the VIAL custom-value protocol.
static uint16_t pointer_speed = 1000;

void studio_pointer_set_speed(uint16_t speed) {
    pointer_speed = speed;
}

uint16_t studio_pointer_get_speed(void) {
    return pointer_speed;
}

// Deadzones as raw integers (0-200 stick, 0-50 slider): two for the pointing
// stick axes and four for the gesture-pad sliders. Sub-threshold deltas are
// zeroed so at-rest jitter and tiny movements don't register.
static uint16_t deadzones[STUDIO_DZ_COUNT] = {0, 0, 0, 0, 0, 0};

void studio_pointer_set_deadzone(uint8_t which, uint16_t value) {
    if (which < STUDIO_DZ_COUNT)
        deadzones[which] = value;
}

uint16_t studio_pointer_get_deadzone(uint8_t which) {
    return which < STUDIO_DZ_COUNT ? deadzones[which] : 0;
}

// Convert a stick deadzone value (0-200) to raw per-tick units (0-80), so 100
// covers roughly half of the ~80 raw/tick peak.
static uint8_t deadzone_raw(uint16_t value) {
    return (uint8_t)((value * 4U + 5U) / 10U);
}

// Gesture pad index (0..3) -> its slider deadzone slot.
static uint8_t slider_deadzone_slot(uint8_t pad) {
    switch (pad) {
    case 0: return STUDIO_DZ_SLIDER_LEFT;
    case 3: return STUDIO_DZ_SLIDER_RIGHT;
    case 1: return STUDIO_DZ_SLIDER_BOTTOM_LEFT;
    default: return STUDIO_DZ_SLIDER_BOTTOM_RIGHT; // pad 2
    }
}

// Raw slide-unit threshold (0 = off) for a gesture pad: value / 10, so 30
// filters deltas below 3 (the slide delta range is -64..64). Values above the
// 0-50 range are stale (old 0-200 scale) and treated as off.
uint8_t studio_pointer_slider_deadzone_raw(uint8_t pad) {
    const uint16_t v = deadzones[slider_deadzone_slot(pad)];
    return v > 50 ? 0 : (uint8_t)(v / 10U);
}

// TrackPoint-scroll speed as a raw integer (1000 = 1x), separate for the
// horizontal (X) and vertical (Y) axes.
static uint16_t scroll_speed_x = 1000;
static uint16_t scroll_speed_y = 1000;

void studio_pointer_set_scroll_speed(uint16_t x_speed, uint16_t y_speed) {
    scroll_speed_x = x_speed;
    scroll_speed_y = y_speed;
}

uint16_t studio_pointer_get_scroll_x_speed(void) {
    return scroll_speed_x;
}

uint16_t studio_pointer_get_scroll_y_speed(void) {
    return scroll_speed_y;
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
    taskENTER_CRITICAL();
    pending_x = bounded_sum(pending_x, x);
    pending_y = bounded_sum(pending_y, y);
    taskEXIT_CRITICAL();
}

static volatile uint8_t pending_pad_gesture[STUDIO_PAD_GESTURE_COUNT];

void studio_pad_scroll_pulse(uint8_t gesture) {
    if (gesture >= STUDIO_PAD_GESTURE_COUNT)
        return;
    taskENTER_CRITICAL();
    if (pending_pad_gesture[gesture] < 255)
        ++pending_pad_gesture[gesture];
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

// Scale a raw delta by a speed value (1000 = 1x) into integer report units,
// with a fractional accumulator so slow speeds stay smooth instead of dropping
// sub-unit motion. `step` is the number of (raw x speed) units per report unit:
// 1000 for cursor pixels (1:1 at speed 1000), 1000 * STUDIO_SCROLL_UNITS_PER_NOTCH
// for the much finer wheel notches.
static int8_t scale_accum(int16_t value, uint16_t speed, int32_t *acc, int32_t step) {
    *acc += (int32_t)value * (int32_t)speed;
    const int32_t out = *acc / step;
    *acc -= out * step;
    return out > 127 ? 127 : out < -127 ? -127 : (int8_t)out;
}

// Scroll is much finer than cursor movement: the same raw stick delta that
// moves the cursor a few pixels must be divided down before it becomes a wheel
// notch (one notch is roughly a full "line" of scroll on the host). At 100 =
// 1x, STUDIO_SCROLL_UNITS_PER_NOTCH raw units produce a single notch. The
// stick's raw delta per tick is on the order of tens of units, so this must be
// large for the 0-255 speed range to feel usable at the low end.
#define STUDIO_SCROLL_UNITS_PER_NOTCH 128

static int32_t cursor_acc_x;
static int32_t cursor_acc_y;
static int32_t scroll_acc_x;
static int32_t scroll_acc_y;
static uint8_t scroll_gap_ticks;   // ticks left to suppress scroll after an axis switch
static int8_t scroll_axis;         // 0 = unset, 1 = horizontal, -1 = vertical
static bool middle_scroll_held;      // physical middle button held (scroll modifier)
static bool middle_scroll_consumed;  // stick moved while middle held -> cancel the click

// Reset scroll accumulators and axis-switch state (used by tests/diagnostics).
void studio_pointer_scroll_reset(void) {
    scroll_acc_x = scroll_acc_y = 0;
    scroll_gap_ticks = 0;
    scroll_axis = 0;
    middle_scroll_held = false;
    middle_scroll_consumed = false;
}

// The physical middle button is consumed as a TrackPoint scroll modifier: while
// it is held the stick scrolls instead of moving the cursor, and the button
// event is cancelled. A tap without stick motion still emits a middle click.
void studio_pointer_middle_button(bool pressed) {
    if (pressed) {
        middle_scroll_held = true;
        middle_scroll_consumed = false;
    } else {
        middle_scroll_held = false;
        if (!middle_scroll_consumed) {
            mouse_button_set(MOUSE_BTN_MIDDLE, true);
            mouse_button_set(MOUSE_BTN_MIDDLE, false);
        }
        middle_scroll_consumed = false;
    }
}

static bool process_middle_button(uint32_t key, bool pressed) {
    if ((key & 0xFFFF) != HID_KEY_MOUSE_BTN3)
        return false;
    studio_pointer_middle_button(pressed);
    return true;
}

DMK_HOOK_SUBSCRIBER(studio_middle_button_hooks, .process_key = process_middle_button);

// Calibration diagnostics (GET-only, id 78): peak raw stick delta since the
// last read and the most recent emitted scroll report.
static uint8_t peak_raw_x;
static uint8_t peak_raw_y;
static int8_t last_wheel;
static int8_t last_pan;

void studio_pointer_diagnostics(uint8_t data[6]) {
    data[0] = peak_raw_x;
    data[1] = peak_raw_y;
    data[2] = (uint8_t)last_wheel;
    data[3] = (uint8_t)last_pan;
    data[4] = (uint8_t)(scroll_speed_x / 10U);
    data[5] = (uint8_t)(scroll_speed_y / 10U);
    peak_raw_x = 0;
    peak_raw_y = 0;
}

void keyboard_platform_init(void) {
    studio_ps2_start();
    studio_pads_start();
    studio_led_init();
    studio_radio_start();
}

TickType_t keyboard_platform_timeout(void) {
    return pdMS_TO_TICKS(4);
}

void keyboard_platform_tick(TickType_t now) {
    (void)now;
    studio_power_tick();
    // Serialize motion with the physical button events in the keyboard task.
    taskENTER_CRITICAL();
    const int8_t x = take_delta(&pending_x);
    const int8_t y = take_delta(&pending_y);
    const bool press = pending_stick_press;
    const bool release = pending_stick_release;
    pending_stick_press = pending_stick_release = false;
    uint8_t pulses[STUDIO_PAD_GESTURE_COUNT];
    for (uint8_t i = 0; i < STUDIO_PAD_GESTURE_COUNT; ++i) {
        pulses[i] = pending_pad_gesture[i];
        pending_pad_gesture[i] = 0;
    }
    taskEXIT_CRITICAL();
    // Time-based gap countdown: after a scroll-axis switch we briefly stop
    // emitting so the host's scroll-gesture recognition releases its axis lock.
    if (scroll_gap_ticks)
        --scroll_gap_ticks;
    // TrackPoint-style scroll: while the middle button is held, the pointing
    // stick's motion becomes scroll (Y -> vertical wheel, X -> horizontal pan)
    // instead of cursor movement.
    if (x || y) {
        // Track the peak raw stick delta for calibration diagnostics.
        const uint8_t ax = x < 0 ? (uint8_t)-x : (uint8_t)x;
        const uint8_t ay = y < 0 ? (uint8_t)-y : (uint8_t)y;
        if (ax > peak_raw_x)
            peak_raw_x = ax;
        if (ay > peak_raw_y)
            peak_raw_y = ay;

        // Pointing-stick deadzones (horizontal/vertical) zero each axis below
        // its threshold; they apply to both cursor movement and scroll.
        const uint8_t dzx = deadzone_raw(deadzones[STUDIO_DZ_STICK_X]);
        const uint8_t dzy = deadzone_raw(deadzones[STUDIO_DZ_STICK_Y]);
        const int8_t sx = (dzx && (int32_t)x * x < (int32_t)dzx * dzx) ? 0 : x;
        const int8_t sy = (dzy && (int32_t)y * y < (int32_t)dzy * dzy) ? 0 : y;
        if (sx || sy) {
            if (middle_scroll_held) {
                // The stick moved while the middle button was held: consume the
                // button as a scroll modifier (no middle click on release).
                middle_scroll_consumed = true;

                // Reset an idle axis's accumulator so a stale fractional
                // residual from a previous direction doesn't delay the new one.
                if (!sx) scroll_acc_x = 0;
                if (!sy) scroll_acc_y = 0;

                // Track the current pure scroll axis and open a short gap when
                // it changes (horizontal <-> vertical).
                int8_t axis = 0;
                if (sx && !sy)
                    axis = 1;
                else if (sy && !sx)
                    axis = -1;
                if (axis && scroll_axis && axis != scroll_axis) {
                    // Browsers hold horizontal momentum longer than vertical,
                    // so switching to vertical gets a longer gap to release the
                    // host's scroll-axis lock.
                    scroll_gap_ticks = (axis == -1) ? 24 : 8;  // ~96 ms / ~32 ms
                    scroll_acc_x = scroll_acc_y = 0;
                }
                if (axis)
                    scroll_axis = axis;

                if (scroll_gap_ticks == 0) {
                    const int8_t wheel = scale_accum((int16_t)-sy, scroll_speed_y, &scroll_acc_y,
                                                     1000 * STUDIO_SCROLL_UNITS_PER_NOTCH);
                    const int8_t pan = scale_accum(sx, scroll_speed_x, &scroll_acc_x,
                                                   1000 * STUDIO_SCROLL_UNITS_PER_NOTCH);
                    last_wheel = wheel;
                    last_pan = pan;
                    if (wheel || pan) {
                        // Report pure scroll: the middle button is a local
                        // modifier and was already consumed by the hook, so it
                        // is never sent to the host.
                        mouse_report(mouse_get_buttons(), 0, 0, wheel, pan);
                    }
                }
            } else {
                mouse_move(scale_accum(sx, pointer_speed, &cursor_acc_x, 1000),
                           scale_accum(sy, pointer_speed, &cursor_acc_y, 1000));
            }
        }
    }
    // Inject the stick press as a synthetic key so VIA/VIAL can remap it.
    if (press) {
        stick_click_key = keyboard_resolve_pressed_key(STUDIO_STICK_CLICK_ROW, STUDIO_STICK_CLICK_COL);
        process_key_event(STUDIO_STICK_CLICK_ROW, STUDIO_STICK_CLICK_COL, stick_click_key, true);
    }
    if (release) {
        process_key_event(STUDIO_STICK_CLICK_ROW, STUDIO_STICK_CLICK_COL, stick_click_key, false);
        stick_click_key = 0;
    }
    // Inject gesture-pad slide pulses as synthetic keys so VIA/VIAL can remap
    // each (pad, direction) independently.
    static const uint8_t gesture_rows[STUDIO_PAD_GESTURE_COUNT] = {5, 5, 5, 5, 4, 4, 4, 4};
    static const uint8_t gesture_cols[STUDIO_PAD_GESTURE_COUNT] = {8, 9, 10, 11, 10, 11, 12, 13};
    for (uint8_t g = 0; g < STUDIO_PAD_GESTURE_COUNT; ++g) {
        for (uint8_t n = 0; n < pulses[g]; ++n) {
            const uint8_t row = gesture_rows[g];
            const uint8_t col = gesture_cols[g];
            const uint32_t key = keyboard_resolve_pressed_key(row, col);
            process_key_event(row, col, key, true);
            process_key_event(row, col, key, false);
        }
    }
}
