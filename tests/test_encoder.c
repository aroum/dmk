#include <assert.h>

#include "encoder.h"
#include "hal_gpio.h"
#include "keys.h"
#include "matrix.h"

QueueHandle_t matrix_queue = (void *)1;
const size_t keymap_layers = 2;
const uint32_t encoder_keymap[][4][2] = {{{K_A, K_B}}, {{K_TRNS, K_C}}};
static uint8_t gpio_state = 3;
static uint8_t active_layer = 1;
static matrix_event_t rotation;
static unsigned rotations, key_events;
static uint32_t key;
static bool pressed;

void hal_gpio_init(pin_t pin) { assert(pin < 2); }
void hal_gpio_set_dir(pin_t pin, bool output) { assert(pin < 2 && !output); }
void hal_gpio_pull_up(pin_t pin) { assert(pin < 2); }
bool hal_gpio_get(pin_t pin) { return (gpio_state & (1U << pin)) != 0; }
hal_gpio_snapshot_t hal_gpio_snapshot(void) { return (hal_gpio_snapshot_t){.p0 = gpio_state}; }
bool hal_gpio_snapshot_get(hal_gpio_snapshot_t snapshot, pin_t pin) { return (snapshot.p0 & (1U << pin)) != 0; }
uint8_t layers_get_active(void) { return active_layer; }
uint16_t layers_get_state(void) { return active_layer ? 3 : 1; }

BaseType_t xQueueSend(QueueHandle_t queue, const void *event, TickType_t wait) {
    assert(queue == matrix_queue && wait == portMAX_DELAY);
    rotation = *(const matrix_event_t *)event;
    ++rotations;
    return pdTRUE;
}

void process_key_event(uint8_t row, uint8_t col, uint32_t code, bool down) {
    assert(row == 0xFF && col == 0xFF);
    key = code;
    pressed = down;
    ++key_events;
}

static void sample(uint8_t state) {
    gpio_state = state;
    encoder_scan();
}

int main(void) {
    encoder_init();
    sample(1); sample(0); sample(2); sample(3);
    assert(rotations == 1 && rotation.row == 0xFF && rotation.col == 0);
    bool first_direction = rotation.pressed;
    sample(2); sample(0); sample(1); sample(3);
    assert(rotations == 2 && rotation.pressed != first_direction);

    encoder_process_event(0, false);
    assert(key_events == 1 && key == K_A && pressed);
    assert(encoder_check_timeouts(1) == 20);
    assert(encoder_check_timeouts(21) == portMAX_DELAY);
    assert(key_events == 2 && key == K_A && !pressed);

    encoder_process_event(0, true);
    assert(key_events == 3 && key == K_C && pressed);
    active_layer = 0;
    assert(encoder_check_timeouts(41) == portMAX_DELAY);
    assert(key_events == 4 && key == K_C && !pressed);
}
