#include <assert.h>
#include <setjmp.h>
#include <string.h>

#include "config.h"
#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "hooks.h"
#include "keys.h"
#include "layers.h"
#include "matrix.h"
#include "vial.h"

void matrix_init(void);
void matrix_scan(void);

static const pin_t rows[] = ROW_PINS;
static const pin_t cols[] = COL_PINS;
static uint16_t closed[6];
static unsigned row_activations;
static unsigned driven_rows;
static bool exercise_wake, irq_armed, notified;
static unsigned wake_waits;
static bool (*irq_callback)(void);
static jmp_buf finished;
static matrix_event_t events[12];
static size_t num_events;

volatile bool usb_mounted = true;
TickType_t g_mock_ticks;
QueueHandle_t matrix_queue = (void *)1;

vial_storage_t vial_storage;
extern const uint32_t keymap[][NUM_KEYS];
extern const size_t keymap_layers;

void hal_gpio_init(pin_t pin) { (void)pin; }
void hal_gpio_set_dir(pin_t pin, bool output) { (void)pin; (void)output; }
void hal_gpio_pull_up(pin_t pin) { (void)pin; }
void hal_gpio_pull_down(pin_t pin) { (void)pin; }
void hal_sleep_us(uint32_t us) { (void)us; }
bool keyboard_power_saving_enabled(void) { return false; }
void hooks_dispatch_layer_change(uint8_t current) { (void)current; }

void hal_gpio_put(pin_t pin, bool value) {
    size_t row = 0;
    while (row < sizeof(rows) && rows[row] != pin)
        ++row;
    assert(row < sizeof(rows));
    if (value) {
        driven_rows &= ~(1U << row);
    } else {
        driven_rows |= 1U << row;
        ++row_activations;
    }
}

hal_gpio_snapshot_t hal_gpio_snapshot(void) {
    assert(driven_rows && __builtin_popcount(driven_rows) == 1);
    const unsigned row = (unsigned)__builtin_ctz(driven_rows);
    uint32_t levels = UINT16_MAX;
    for (size_t col = 0; col < NUM_COLS; ++col) {
        if (closed[row] & (1U << col))
            levels &= ~(1U << (cols[col] - 32U));
    }
    return (hal_gpio_snapshot_t){.p1 = levels};
}

bool hal_gpio_snapshot_get(hal_gpio_snapshot_t state, pin_t pin) {
    assert(pin >= 32 && pin < 48);
    return (state.p1 & (1U << (pin - 32U))) != 0;
}

BaseType_t xQueueSend(QueueHandle_t queue, const void *event, TickType_t timeout) {
    (void)timeout;
    assert(queue == matrix_queue && num_events < sizeof(events) / sizeof(events[0]));
    events[num_events++] = *(const matrix_event_t *)event;
    if (exercise_wake && events[num_events - 1].pressed)
        closed[0] = 0;

    return pdTRUE;
}

TaskHandle_t xTaskGetCurrentTaskHandle(void) { return (void *)1; }

void hal_gpio_level_irq_init(const pin_t *pins, size_t count, bool active_high, bool (*callback)(void)) {
    assert(count == NUM_COLS && !active_high);
    for (size_t col = 0; col < count; ++col)
        assert(pins[col] == cols[col]);
    irq_callback = callback;
}

void hal_gpio_level_irq_enable(bool enabled) {
    irq_armed = enabled;
}

void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t *woken) {
    assert(task == xTaskGetCurrentTaskHandle() && !irq_armed);
    notified = true;
    *woken = pdTRUE;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t timeout) {
    assert(clear && timeout == portMAX_DELAY && irq_armed);
    assert(driven_rows == (1U << sizeof(rows)) - 1U);
    if (++wake_waits == 2) {
        assert(num_events == 2);
        longjmp(finished, 1);
    }
    assert(num_events == 0);
    closed[0] = 1; // Key closes while all rows are asserted.
    irq_armed = false; // One-shot HAL disarms before notifying.
    assert(irq_callback() && notified);
    notified = false;
    return 1;
}

static void scan_debounced(void) {
    for (unsigned i = 0; i < 6; ++i)
        matrix_scan();
}

static void expect(size_t i, uint8_t row, uint8_t col, bool pressed, uint32_t keycode) {
    assert(i < num_events);
    assert(events[i].row == row && events[i].col == col && events[i].pressed == pressed);
    assert(layers_lookup_key(row, col) == keycode);
}

int main(void) {
    matrix_init();
    layers_init();
    // Populate the VIAL dynamic keymap from the static keymap for the host test.
    memset(&vial_storage, 0, sizeof(vial_storage));
    for (unsigned l = 0; l < keymap_layers && l < DYNAMIC_KEYMAP_MAX_LAYERS; ++l)
        for (unsigned k = 0; k < NUM_KEYS; ++k)
            vial_storage.data.keymap[l][k] = keymap[l][k];
    matrix_scan();
    assert(num_events == 0 && row_activations == 6);
    assert(keyboard_get_flat_key_index(6, 0) == -1);
    assert(keyboard_get_flat_key_index(7, 0) == -1);

    closed[2] = 3;
#ifdef STUDIO_JIS
    assert(layers_lookup_key(1, 14) == K_JYEN);
    assert(layers_lookup_key(3, 11) == K_RO);
    assert(layers_lookup_key(4, 4) == K_MHEN);
    assert(layers_lookup_key(4, 6) == K_HENK);
    assert(layers_lookup_key(4, 7) == K_KANA);
    const uint8_t fn_row = 4, fn_col = 0;
#else
    const uint8_t fn_row = 3, fn_col = 14;
#endif
    closed[fn_row] = 1U << fn_col;
    matrix_scan();
    assert(num_events == 0);
    scan_debounced();
    assert(num_events == 3);
    expect(0, 2, 0, true, K_LCTL);
    expect(1, 2, 1, true, K_A);
    expect(2, fn_row, fn_col, true, MO(1));

    layers_on(1);
    closed[0] = 1U << 1;
    closed[5] = 7U << 4;
    scan_debounced();
    assert(num_events == 7);
    expect(3, 0, 1, true, K_F1);
    expect(4, 5, 4, true, MS_BTN1);
    expect(5, 5, 5, true, MS_BTN3);
    expect(6, 5, 6, true, MS_BTN2);

    closed[0] = 0;
    closed[fn_row] = 0;
    scan_debounced();
    assert(num_events == 9);
    expect(7, 0, 1, false, K_F1);
    expect(8, fn_row, fn_col, false, MO(1));
    layers_off(1);
    assert(layers_lookup_key(0, 1) == K_1);

    // Release the remaining keys, then exercise sleep, wake and rearm.
    closed[2] = closed[5] = 0;
    num_events = 0;
    scan_debounced();
    num_events = 0;
    exercise_wake = true;
    if (setjmp(finished) == 0)
        matrix_task(NULL);
    expect(0, 0, 0, true, K_ESC);
    expect(1, 0, 0, false, K_ESC);
}
