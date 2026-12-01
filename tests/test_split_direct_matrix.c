#include <assert.h>
#include <stdio.h>
#include <setjmp.h>
#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "matrix.h"
#include "split.h"

volatile bool usb_mounted = true;
bool keyboard_power_saving_enabled(void) { return false; }

TickType_t g_mock_ticks;
QueueHandle_t matrix_queue = (void *)1;
#ifdef DIRECT_PINS_ACTIVE_HIGH
#define IDLE_LEVELS UINT32_C(0)
#else
#define IDLE_LEVELS UINT32_MAX
#endif
#define PRESSED_LEVELS (IDLE_LEVELS ^ (1u << 1))

static uint32_t gpio_levels = IDLE_LEVELS;
#ifdef MATRIX_SCAN_IRQ
static bool drive_active;
#endif
static matrix_event_t last_event;
static unsigned event_count;
void hal_gpio_init(pin_t pin) { (void)pin; }
void hal_gpio_set_dir(pin_t pin, bool output) { (void)pin; (void)output; }
void hal_gpio_put(pin_t pin, bool value) {
#if defined(MATRIX_SCAN_IRQ) && !defined(MATRIX_TYPE_DIRECT_PIN)
    assert(pin == 3);
    drive_active = !value; // Both driven-matrix fixtures use active-low GPIO.
#else
    (void)pin;
    (void)value;
#endif
}
bool hal_gpio_get(pin_t pin) { return (gpio_levels & (1u << pin)) != 0; }
void hal_gpio_pull_up(pin_t pin) { (void)pin; }
void hal_gpio_pull_down(pin_t pin) { (void)pin; }
void hal_sleep_us(uint32_t us) { (void)us; }
hal_gpio_snapshot_t hal_gpio_snapshot(void) {
#ifdef MATRIX_SCAN_IRQ
    if (g_mock_ticks == 1 || g_mock_ticks >= 12)
        gpio_levels = IDLE_LEVELS;
    else if (g_mock_ticks >= 2)
        gpio_levels = PRESSED_LEVELS;
#endif
    return (hal_gpio_snapshot_t){gpio_levels, 0, 0};
}
bool hal_gpio_snapshot_get(hal_gpio_snapshot_t snapshot, pin_t pin) { return (snapshot.p0 & (1u << pin)) != 0; }
bool is_master(void) { return true; }
void split_send_event(matrix_event_t *event) { (void)event; assert(false); }
BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait) {
    (void)wait; assert(queue == matrix_queue); last_event = *(const matrix_event_t *)item; ++event_count;
#ifdef MATRIX_SCAN_IRQ
#ifdef TEST_COL2ROW
    assert(last_event.row == 1 && last_event.col == 0);
#else
    assert(last_event.row == 0 && last_event.col == 1);
#endif
    assert(last_event.pressed == (event_count == 1));
    assert(g_mock_ticks == (last_event.pressed ? 4 : 15));
#endif
    return pdTRUE;
}
void matrix_init(void);
void matrix_scan(void);
#ifdef TEST_COL2ROW
#define TEST_ROW 1
#define TEST_COL 0
#else
#define TEST_ROW 0
#define TEST_COL 1
#endif

#ifdef MATRIX_SCAN_IRQ
static jmp_buf finished;
static bool armed, notified;
static unsigned waits;
static bool (*irq_callback)(void);

TaskHandle_t xTaskGetCurrentTaskHandle(void) { return (void *)1; }

void hal_gpio_level_irq_init(const pin_t *pins, size_t count, bool active_high, bool (*callback)(void)) {
    assert(pins && count);
    assert(active_high == (IDLE_LEVELS == 0));
    irq_callback = callback;
}

void hal_gpio_level_irq_enable(bool enabled) { armed = enabled; }

void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t *woken) {
    assert(task == xTaskGetCurrentTaskHandle() && !armed);
    notified = true;
    *woken = pdTRUE;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t timeout) {
    assert(clear && timeout == portMAX_DELAY && armed && !notified);
#ifdef MATRIX_TYPE_DIRECT_PIN
    assert(!drive_active);
#else
    assert(drive_active);
#endif
    switch (++waits) {
    case 1:
        assert(event_count == 0 && g_mock_ticks == 0);
        gpio_levels = PRESSED_LEVELS;
        break;
    case 2:
        // The one-sample transient returned to IRQ wait without a press.
        assert(event_count == 0 && g_mock_ticks == 1);
        ++g_mock_ticks;
        break;
    case 3:
        assert(event_count == 2 && g_mock_ticks == 15);
        assert(!last_event.pressed && !matrix_is_pressed(TEST_ROW, TEST_COL));
        longjmp(finished, 1);
    default:
        assert(false);
    }
    armed = false;
    assert(irq_callback());
    assert(notified);
    notified = false;
    return 1;
}

int main(void) {
    if (setjmp(finished) == 0)
        matrix_task(NULL);
    puts("matrix IRQ wake, bounce, press and release tests passed");
}
#else
int main(void) {
    matrix_init();
    matrix_scan();
    assert(!matrix_is_pressed(TEST_ROW, TEST_COL) && !matrix_is_pressed(1, 1));
    gpio_levels = PRESSED_LEVELS;
    matrix_scan();
    assert(event_count == 1 && last_event.row == TEST_ROW && last_event.col == TEST_COL && last_event.pressed);
    assert(matrix_is_pressed(TEST_ROW, TEST_COL));
    assert(!matrix_is_pressed(1, 1)); // split snapshots must not invent another row
    gpio_levels = IDLE_LEVELS;
    for (unsigned i = 0; i < 7; ++i) matrix_scan();
    assert(event_count == 2 && !last_event.pressed && !matrix_is_pressed(TEST_ROW, TEST_COL));
    puts("split matrix debounce and snapshot tests passed");
    return 0;
}
#endif
