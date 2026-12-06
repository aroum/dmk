#include <assert.h>

#include "config.h"
#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "hooks.h"
#include "keys.h"
#include "layers.h"
#include "matrix.h"

void matrix_init(void);
void matrix_scan(void);

static const pin_t rows[] = ROW_PINS;
static const pin_t cols[] = COL_PINS;
static uint16_t closed[6];
static unsigned row_activations;
static int driven_row = -1;
static matrix_event_t events[12];
static size_t num_events;

volatile bool usb_mounted = true;
TickType_t g_mock_ticks;
QueueHandle_t matrix_queue = (void *)1;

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
        assert(driven_row == -1 || driven_row == (int)row);
        driven_row = -1;
    } else {
        assert(driven_row == -1);
        driven_row = (int)row;
        ++row_activations;
    }
}

hal_gpio_snapshot_t hal_gpio_snapshot(void) {
    assert(driven_row >= 0);
    uint32_t levels = UINT16_MAX;
    for (size_t col = 0; col < NUM_COLS; ++col) {
        if (closed[driven_row] & (1U << col))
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
    return pdTRUE;
}

static void expect(size_t i, uint8_t row, uint8_t col, bool pressed, uint32_t keycode) {
    assert(i < num_events);
    assert(events[i].row == row && events[i].col == col && events[i].pressed == pressed);
    assert(layers_lookup_key(row, col) == keycode);
}

int main(void) {
    matrix_init();
    layers_init();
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
    assert(num_events == 3);
    expect(0, 2, 0, true, K_LCTL);
    expect(1, 2, 1, true, K_A);
    expect(2, fn_row, fn_col, true, MO(1));

    layers_on(1);
    closed[0] = 1U << 1;
    closed[5] = 7U << 4;
    matrix_scan();
    assert(num_events == 7);
    expect(3, 0, 1, true, K_F1);
    expect(4, 5, 4, true, MS_BTN1);
    expect(5, 5, 5, true, MS_BTN3);
    expect(6, 5, 6, true, MS_BTN2);

    closed[0] = 0;
    closed[fn_row] = 0;
    for (unsigned i = 0; i < 6; ++i)
        matrix_scan();
    assert(num_events == 9);
    expect(7, fn_row, fn_col, false, MO(1));
    expect(8, 0, 1, false, K_F1);
    layers_off(1);
    assert(layers_lookup_key(0, 1) == K_1);
}
