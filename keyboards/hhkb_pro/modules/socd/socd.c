#include "socd.h"

#include "keyboard.h"
#include "keys.h"
#include "task.h"

enum { LAST_INPUT, ABSOLUTE, NEUTRAL };
enum { ENABLED = 1, MODE_SHIFT = 1, MODE_MASK = 3, PRIORITY_SHIFT = 3, DELAY_SHIFT = 5 };
enum { NONE = 2 };

volatile uint16_t socd_config;

typedef struct {
    uint8_t held[2];
    uint8_t sent[2];
    uint8_t last;
    uint8_t target;
    TickType_t started;
} socd_axis_t;

static socd_axis_t axes[2] = {{.target = NONE}, {.target = NONE}};
static const uint8_t keycodes[2][2] = {{K_W, K_S}, {K_A, K_D}};
static uint16_t active_config;
static uint8_t pending_axes;

bool socd_via(uint8_t op, uint8_t id, uint8_t value, uint8_t *reply) {
    static const uint8_t shifts[] = {0, MODE_SHIFT, PRIORITY_SHIFT, PRIORITY_SHIFT + 1, DELAY_SHIFT};
    static const uint8_t limits[] = {1, NEUTRAL, 1, 1, SOCD_DELAY_MAX};
    unsigned index = (unsigned)id - SOCD_VIA_FIRST;
    if (index >= sizeof(shifts))
        return false;

    unsigned shift = shifts[index];
    unsigned mask = (index == 1 ? MODE_MASK : limits[index]) << shift;
    uint16_t config = socd_config;
    if (op == 0x08) {
        *reply = (config & mask) >> shift;
        return true;
    }
    if (op != 0x07 || value > limits[index])
        return false;

    socd_config = (config & ~mask) | (value << shift);
    return true;
}

static uint8_t winner(const socd_axis_t *axis, unsigned index) {
    if (!axis->held[0])
        return axis->held[1] ? 1 : NONE;
    if (!axis->held[1])
        return 0;

    unsigned mode = (active_config >> MODE_SHIFT) & MODE_MASK;
    if (mode == ABSOLUTE)
        return (active_config >> (PRIORITY_SHIFT + index)) & 1;
    return mode == NEUTRAL ? NONE : axis->last;
}

static void send_count(unsigned index, unsigned direction, uint8_t count) {
    uint8_t *sent = &axes[index].sent[direction];
    while (*sent != count) {
        bool pressed = *sent < count;
        *sent += pressed ? 1 : -1;
        keyboard_send_key(keycodes[index][direction], pressed);
    }
}

static void cancel_pending(unsigned index) {
    pending_axes &= ~(1U << index);
    axes[index].target = NONE;
}

// Apply changes in the keyboard task, which also owns all output counts.
static void apply_config(uint16_t config) {
    bool was_enabled = active_config & ENABLED;
    active_config = config;
    if (!was_enabled && !(config & ENABLED))
        return;

    for (unsigned i = 0; i < 2; ++i) {
        socd_axis_t *axis = &axes[i];
        cancel_pending(i);
        if (!was_enabled) {
            axis->sent[0] = axis->held[0];
            axis->sent[1] = axis->held[1];
        }
        if (config & ENABLED) {
            uint8_t target = winner(axis, i);
            if (target != 0)
                send_count(i, 0, 0);
            if (target != 1)
                send_count(i, 1, 0);
            if (target != NONE)
                send_count(i, target, axis->held[target]);
        } else {
            send_count(i, 0, axis->held[0]);
            send_count(i, 1, axis->held[1]);
        }
    }
}

bool socd_process_key(uint32_t key, bool pressed) {
    unsigned index = key == K_A || key == K_D;
    if (!index && key != K_W && key != K_S)
        return false;
    unsigned direction = key == K_D || key == K_S;
    socd_axis_t *axis = &axes[index];

    uint16_t config = socd_config;
    if (config != active_config)
        apply_config(config);

    bool opposite_was_held = axis->held[direction ^ 1] != 0;
    bool both_were_held = opposite_was_held && axis->held[direction];
    if (pressed) {
        ++axis->held[direction];
        axis->last = direction;
    } else if (axis->held[direction]) {
        --axis->held[direction];
    }

    if (!(config & ENABLED))
        return false;

    uint8_t target = winner(axis, index);
    if (target == axis->target && target != NONE)
        return true;
    bool was_pending = axis->target != NONE;
    cancel_pending(index);
    if (target != 0)
        send_count(index, 0, 0);
    if (target != 1)
        send_count(index, 1, 0);
    if (target == NONE)
        return true;

    if (!axis->sent[target] && (config >> DELAY_SHIFT) && (both_were_held || opposite_was_held || was_pending)) {
        axis->started = xTaskGetTickCount();
        axis->target = target;
        pending_axes |= 1U << index;
    } else {
        send_count(index, target, axis->held[target]);
    }
    return true;
}

TickType_t socd_check_timeouts(TickType_t now) {
    uint16_t config = socd_config;
    if (config != active_config)
        apply_config(config);

    TickType_t wait = portMAX_DELAY;
    if (pending_axes) {
        TickType_t delay = pdMS_TO_TICKS(config >> DELAY_SHIFT);
        for (unsigned i = 0; i < 2; ++i) {
            if (!(pending_axes & (1U << i)))
                continue;
            socd_axis_t *axis = &axes[i];
            TickType_t elapsed = now - axis->started;
            if (elapsed >= delay) {
                uint8_t target = axis->target;
                cancel_pending(i);
                send_count(i, target, axis->held[target]);
            } else if (delay - elapsed < wait) {
                wait = delay - elapsed;
            }
        }
    }
    return wait;
}
