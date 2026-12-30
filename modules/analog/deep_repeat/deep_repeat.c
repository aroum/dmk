#include "deep_repeat.h"
#include "ec_settings.h"
#include "keys.h"
#include "usb.h"

enum {
    ARROWS = 2,
    PAGES = 4,
    EDITING = 8,
    RATE_SHIFT = 10,
    MAX_DEPTH = 100,
    MIN_RATE = 5,
    MAX_RATE = 60,
    FIRST_REPEAT_DELAY_MS = 250,
    DEFAULT_CONFIG = ARROWS | PAGES | EDITING | ((85 - HHKB_REPEAT_MIN_DEPTH) << HHKB_REPEAT_DEPTH_SHIFT) |
                     (40 << RATE_SHIFT),
};

volatile uint16_t hhkb_repeat_config = DEFAULT_CONFIG;
volatile uint8_t hhkb_repeat_depth[MATRIX_ROWS][MATRIX_COLS];

static const uint8_t usages[] = {
    HID_KEY_ARROW_RIGHT, HID_KEY_ARROW_LEFT, HID_KEY_ARROW_DOWN, HID_KEY_ARROW_UP,
    HID_KEY_PAGE_UP, HID_KEY_PAGE_DOWN, HID_KEY_DELETE, HID_KEY_BACKSPACE,
};
static const uint8_t categories[] = {ARROWS, ARROWS, ARROWS, ARROWS, PAGES, PAGES, EDITING, EDITING};

// Track physical ownership by position, and time repeats by distinct HID usage.
static uint8_t held[MATRIX_ROWS][MATRIX_COLS];
static TickType_t next_repeat[sizeof(usages)];
static uint8_t deep_usages;
static uint8_t active;

uint16_t hhkb_repeat_save(void) {
    uint16_t config = hhkb_repeat_config;
    return config == DEFAULT_CONFIG ? 0 : config;
}

void hhkb_repeat_load(uint16_t config) {
    unsigned rate = config >> RATE_SHIFT;
    unsigned depth = ((config >> HHKB_REPEAT_DEPTH_SHIFT) & HHKB_REPEAT_DEPTH_MASK) + HHKB_REPEAT_MIN_DEPTH;
    hhkb_repeat_config = rate >= MIN_RATE && rate <= MAX_RATE && depth <= MAX_DEPTH ? config : DEFAULT_CONFIG;
}

bool hhkb_repeat_via(uint8_t op, uint8_t id, uint8_t value, uint8_t *reply) {
    unsigned field = id - HHKB_REPEAT_VIA_FIRST;
    unsigned shift = field < 4 ? field : field == 4 ? HHKB_REPEAT_DEPTH_SHIFT : RATE_SHIFT;
    unsigned mask = field < 4 ? 1 : 63;
    unsigned min = field == 4 ? HHKB_REPEAT_MIN_DEPTH : field == 5 ? MIN_RATE : 0;
    unsigned max = field == 4 ? MAX_DEPTH : field == 5 ? MAX_RATE : 1;
    unsigned offset = field == 4 ? HHKB_REPEAT_MIN_DEPTH : 0;
    uint16_t config = hhkb_repeat_config;
    if (op == 0x08) {
        *reply = ((config >> shift) & mask) + offset;
    } else {
        if (value < min || value > max)
            return false;
        hhkb_repeat_config = (config & ~(mask << shift)) | ((value - offset) << shift);
        hhkb_settings_mark_dirty();
    }
    return true;
}

void hhkb_repeat_key(uint8_t row, uint8_t col, uint32_t key, bool pressed) {
    if (row >= MATRIX_ROWS || col >= MATRIX_COLS)
        return;
    uint8_t *slot = &held[row][col];
    if (*slot) {
        deep_usages &= ~(1U << (*slot - 1));
        --active;
        *slot = 0;
    }
    if (pressed) {
        for (unsigned i = 0; i < sizeof(usages); ++i) {
            if (usages[i] == key) {
                *slot = i + 1;
                ++active;
                break;
            }
        }
    }
}

TickType_t hhkb_repeat_tick(TickType_t now) {
    uint16_t config = hhkb_repeat_config;
    if (!active || !(config & HHKB_REPEAT_ENABLED)) {
        deep_usages = 0;
        return portMAX_DELAY;
    }

    uint8_t deep = 0;
    for (unsigned row = 0; row < MATRIX_ROWS; ++row) {
        for (unsigned col = 0; col < MATRIX_COLS; ++col) {
            uint8_t usage = held[row][col];
            if (!usage || !(config & categories[usage - 1]))
                continue;
            unsigned bit = 1U << (usage - 1);
            if (hhkb_repeat_depth[row][col] >= ((deep_usages & bit) ? 1 : 2))
                deep |= bit;
        }
    }

    unsigned rate = config >> RATE_SHIFT;
    TickType_t period = (configTICK_RATE_HZ + rate / 2U) / rate;
    TickType_t wait = pdMS_TO_TICKS(5);
    uint8_t keys[sizeof(usages)];
    unsigned count = 0;
    for (unsigned i = 0; i < sizeof(usages); ++i) {
        unsigned bit = 1U << i;
        if (!(deep & bit))
            continue;
        if (!(deep_usages & bit)) {
            // A short deep press should only send its original keydown.
            next_repeat[i] = now + pdMS_TO_TICKS(FIRST_REPEAT_DELAY_MS);
        } else if ((int32_t)(now - next_repeat[i]) >= 0) {
            keys[count++] = usages[i];
            next_repeat[i] = now + period;
        }
        TickType_t remaining = next_repeat[i] - now;
        if (remaining < wait)
            wait = remaining;
    }
    deep_usages = deep;
    if (count)
        usb_repeat_keys(keys, count);
    return wait;
}
