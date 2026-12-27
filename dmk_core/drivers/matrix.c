// FreeRTOS includes
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

// HAL includes
#include "hal_gpio.h"

// General C includes
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Project includes
#include "config.h"
#include "keyboard.h"
#include "led.h"
#include "matrix.h"
#include "split.h"
#include "task_internal.h"
#include "tusb.h"

#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
#include "encoder.h"
#endif

/*
 * Matrix scan types:
 * - ROW2COL: Rows are driven, columns are read.
 * - COL2ROW: Columns are driven, rows are read.
 * - DIRECT:  Direct per-key GPIO connection to GND/VCC.
 * - MH3SS2:  Multi-sensor Hall effect matrix mode.
 */
#define MATRIX_TYPE_ROW2COL_VAL 1
#define MATRIX_TYPE_COL2ROW_VAL 2
#define MATRIX_TYPE_DIRECT_VAL 3
#define MATRIX_TYPE_MH3SS2_VAL 4

#define ROW2COL MATRIX_TYPE_ROW2COL_VAL
#define COL2ROW MATRIX_TYPE_COL2ROW_VAL
#define DIRECT MATRIX_TYPE_DIRECT_VAL
#define MH3SS2 MATRIX_TYPE_MH3SS2_VAL

#ifndef MATRIX_TYPE
#if defined(MATRIX_MH3SS2)
#define MATRIX_TYPE MH3SS2
#elif defined(MATRIX_TYPE_ROW2COL)
#define MATRIX_TYPE ROW2COL
#elif defined(MATRIX_TYPE_COL2ROW)
#define MATRIX_TYPE COL2ROW
#elif defined(MATRIX_TYPE_DIRECT_PIN)
#define MATRIX_TYPE DIRECT
#else
#define MATRIX_TYPE ROW2COL
#endif
#endif

#ifndef MH3SS2_ROW_PINS_PER_KEY
#define MH3SS2_ROW_PINS_PER_KEY 1
#endif

// Settling delay in microseconds, implemented by the platform timebase.
#ifndef MATRIX_IO_DELAY_US
#define MATRIX_IO_DELAY_US 1
#endif

static inline void matrix_settle_delay(void) {
#if MATRIX_IO_DELAY_US > 0
    hal_sleep_us(MATRIX_IO_DELAY_US);
#endif
}

// Shared default for polling lockout and interrupt-mode debouncing.
#ifndef DEBOUNCE
#define DEBOUNCE 5
#endif

// Legacy public setting remains a fallback for existing keyboard configs.
#ifndef MATRIX_SCAN_INTERVAL_MS
#define MATRIX_SCAN_INTERVAL_MS 1
#endif

#if defined(MATRIX_SCAN_IRQ)
#ifndef MATRIX_SCAN_IRQ_INTERVAL_MS
#define MATRIX_SCAN_IRQ_INTERVAL_MS MATRIX_SCAN_INTERVAL_MS
#endif
#if MATRIX_SCAN_IRQ_INTERVAL_MS < 1
#error "MATRIX_SCAN_IRQ_INTERVAL_MS must be positive"
#endif
#define SCAN_INTERVAL_MS MATRIX_SCAN_IRQ_INTERVAL_MS
#else
#ifndef MATRIX_POLL_INTERVAL_MS
#define MATRIX_POLL_INTERVAL_MS MATRIX_SCAN_INTERVAL_MS
#endif
#if MATRIX_POLL_INTERVAL_MS < 1
#error "MATRIX_POLL_INTERVAL_MS must be positive"
#endif
#define SCAN_INTERVAL_MS MATRIX_POLL_INTERVAL_MS
#endif

#define DEBOUNCE_TICKS (DEBOUNCE / SCAN_INTERVAL_MS)

#if (DEBOUNCE_TICKS < 1)
#undef DEBOUNCE_TICKS
#define DEBOUNCE_TICKS 1
#endif

#if defined(MATRIX_ACTIVE_LOW)
#define MATRIX_DRV_ACT 0
#define MATRIX_DRV_IDL 1
#define MATRIX_READ(pin) (!hal_gpio_get(pin))
#define MATRIX_READ_SNAPSHOT(snap, pin) (!hal_gpio_snapshot_get(snap, pin))
#define MATRIX_PULL_UP true
#else
#define MATRIX_DRV_ACT 1
#define MATRIX_DRV_IDL 0
#define MATRIX_READ(pin) (hal_gpio_get(pin))
#define MATRIX_READ_SNAPSHOT(snap, pin) (hal_gpio_snapshot_get(snap, pin))
#define MATRIX_PULL_UP false
#endif

#if defined(DIRECT_PINS_ACTIVE_HIGH)
#define DIRECT_PULL_UP false
#define DIRECT_READ(pin) (hal_gpio_get(pin))
#define DIRECT_READ_SNAPSHOT(snap, pin) (hal_gpio_snapshot_get(snap, pin))
#else
#define DIRECT_PULL_UP true
#define DIRECT_READ(pin) (!hal_gpio_get(pin))
#define DIRECT_READ_SNAPSHOT(snap, pin) (!hal_gpio_snapshot_get(snap, pin))
#endif

// Physical pin mapping arrays derived from config.h
#if defined(COL_PINS) && defined(ROW_PINS)
static const pin_t columns_gpios[] = COL_PINS;
static const pin_t rows_gpios[] = ROW_PINS;
#define CUR_NUM_COLS (sizeof(columns_gpios) / sizeof(columns_gpios[0]))
#define CUR_NUM_ROWS (sizeof(rows_gpios) / sizeof(rows_gpios[0]))

#if (MATRIX_TYPE == MH3SS2)
#ifndef MH3SS2_COLS_PER_ROW_BANK
#define MH3SS2_COLS_PER_ROW_BANK CUR_NUM_COLS
#endif
#endif

// Unified drive and sense pin abstractions to deduplicate ROW2COL and COL2ROW logic
#if (MATRIX_TYPE == ROW2COL)
#define MATRIX_DRV_PINS rows_gpios
#define MATRIX_NUM_DRV CUR_NUM_ROWS
#define MATRIX_SENSE_PINS columns_gpios
#define MATRIX_NUM_SENSE CUR_NUM_COLS
#define MATRIX_DISPATCH_KEY(drv, sense, state) matrix_update_key((uint8_t)(sense), (uint8_t)(drv), state)
#elif (MATRIX_TYPE == COL2ROW)
#define MATRIX_DRV_PINS columns_gpios
#define MATRIX_NUM_DRV CUR_NUM_COLS
#define MATRIX_SENSE_PINS rows_gpios
#define MATRIX_NUM_SENSE CUR_NUM_ROWS
#define MATRIX_DISPATCH_KEY(drv, sense, state) matrix_update_key((uint8_t)(drv), (uint8_t)(sense), state)
#endif

#elif defined(DIRECT_PINS)
static const pin_t direct_pins[] = DIRECT_PINS;
#define CUR_NUM_KEYS (sizeof(direct_pins) / sizeof(direct_pins[0]))
#else
#error "Pin configuration is missing! Define COL_PINS and ROW_PINS, or DIRECT_PINS in config.h"
#endif

#if defined(MATRIX_SCAN_IRQ)
#ifndef HAL_GPIO_LEVEL_IRQ_SUPPORTED
#error "MATRIX_SCAN_IRQ requires GPIO level interrupt support"
#endif

#ifndef MATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS
#ifdef MATRIX_DEBOUNCE_PRESS_MS
#define MATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS MATRIX_DEBOUNCE_PRESS_MS
#else
#define MATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS DEBOUNCE
#endif
#endif
#ifndef MATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS
#ifdef MATRIX_DEBOUNCE_RELEASE_MS
#define MATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS MATRIX_DEBOUNCE_RELEASE_MS
#else
#define MATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS DEBOUNCE
#endif
#endif

#define DEBOUNCE_SAMPLES(ms) (1 + ((ms) + SCAN_INTERVAL_MS - 1) / SCAN_INTERVAL_MS)
_Static_assert(MATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS >= 0 &&
                   DEBOUNCE_SAMPLES(MATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS) <= UINT8_MAX,
               "Invalid matrix press debounce time");
_Static_assert(MATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS >= 0 &&
                   DEBOUNCE_SAMPLES(MATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS) <= UINT8_MAX,
               "Invalid matrix release debounce time");

#if (MATRIX_TYPE == DIRECT)
#define MATRIX_IRQ_PINS direct_pins
#define MATRIX_IRQ_NUM_PINS CUR_NUM_KEYS
#define MATRIX_IRQ_ACTIVE_HIGH (!DIRECT_PULL_UP)
#elif (MATRIX_TYPE == ROW2COL) || (MATRIX_TYPE == COL2ROW)
#define MATRIX_IRQ_PINS MATRIX_SENSE_PINS
#define MATRIX_IRQ_NUM_PINS MATRIX_NUM_SENSE
#define MATRIX_IRQ_ACTIVE_HIGH (!MATRIX_PULL_UP)
#else
#error "MATRIX_SCAN_IRQ requires ROW2COL, COL2ROW or DIRECT"
#endif
#endif

#ifndef MATRIX_BETWEEN_OUTPUTS_US
#define MATRIX_BETWEEN_OUTPUTS_US 0
#endif

// FreeRTOS queue handle used to send debounced switch events to the keyboard processing task
extern QueueHandle_t matrix_queue;

// Debounce state tracking structures:
// Integrator counters increment on pressed state, decrement on release.
// uint8_t saves 50% RAM compared to uint16_t on RAM-constrained microcontrollers.
#if (MATRIX_TYPE == ROW2COL) || (MATRIX_TYPE == COL2ROW) || (MATRIX_TYPE == MH3SS2)
#define TOTAL_MATRIX_KEYS (NUM_COLS * NUM_ROWS)
static uint8_t debounce_counters[NUM_COLS][NUM_ROWS] = {{0}};
#elif (MATRIX_TYPE == DIRECT)
#define TOTAL_MATRIX_KEYS CUR_NUM_KEYS
static uint8_t debounce_counters[CUR_NUM_KEYS] = {0};
#endif

// Compressed debounced state: 1 bit per key saves RAM compared to 1 byte per key bool array
static uint8_t debounced_bits[(TOTAL_MATRIX_KEYS + 7) / 8] = {0};

static inline bool get_debounced_bit(size_t idx) {
    return (debounced_bits[idx / 8] & (1U << (idx % 8))) != 0;
}

static inline void set_debounced_bit(size_t idx, bool val) {
    if (val) {
        debounced_bits[idx / 8] |= (1U << (idx % 8));
    } else {
        debounced_bits[idx / 8] &= ~(1U << (idx % 8));
    }
}

static void init_pins(const pin_t *pins, size_t count, bool is_output, bool idle_val, bool pull_up) {
    for (size_t i = 0; i < count; ++i) {
        hal_gpio_init(pins[i]);
        hal_gpio_set_dir(pins[i], is_output);
        if (is_output) {
            hal_gpio_put(pins[i], idle_val);
        } else if (pull_up) {
            hal_gpio_pull_up(pins[i]);
        } else {
            hal_gpio_pull_down(pins[i]);
        }
    }
}

#if (MATRIX_TYPE == ROW2COL) || (MATRIX_TYPE == COL2ROW)
static hal_gpio_snapshot_t prev_row_snapshots[MATRIX_NUM_DRV];
static uint8_t active_debounce_per_drv[MATRIX_NUM_DRV] = {0};
static bool matrix_recheck_pending[MATRIX_NUM_DRV] = {false};
#elif (MATRIX_TYPE == DIRECT)
static hal_gpio_snapshot_t prev_direct_snapshot;
static uint8_t active_direct_debounce = 0;
static bool direct_recheck_pending = false;
#endif

/**
 * @brief Initialize matrix GPIO pins and default electrical states (pull-ups/pull-downs).
 */
void matrix_init(void) {
    memset(debounce_counters, 0, sizeof(debounce_counters));
    memset(debounced_bits, 0, sizeof(debounced_bits));
#if (MATRIX_TYPE == ROW2COL) || (MATRIX_TYPE == COL2ROW)
    init_pins(MATRIX_DRV_PINS, MATRIX_NUM_DRV, true, MATRIX_DRV_IDL, false);
    init_pins(MATRIX_SENSE_PINS, MATRIX_NUM_SENSE, false, 0, MATRIX_PULL_UP);
    for (size_t i = 0; i < MATRIX_NUM_DRV; ++i) {
        prev_row_snapshots[i].p0 = 0xFFFFFFFF;
        prev_row_snapshots[i].p1 = 0xFFFFFFFF;
        prev_row_snapshots[i].p2 = 0xFFFFFFFF;
        active_debounce_per_drv[i] = 0;
        matrix_recheck_pending[i] = false;
    }
#elif (MATRIX_TYPE == MH3SS2)
    init_pins(columns_gpios, CUR_NUM_COLS, true, 0, false);
    init_pins(rows_gpios, CUR_NUM_ROWS, false, 0, false);
#elif (MATRIX_TYPE == DIRECT)
    init_pins(direct_pins, CUR_NUM_KEYS, false, 0, DIRECT_PULL_UP);
    prev_direct_snapshot.p0 = 0xFFFFFFFF;
    prev_direct_snapshot.p1 = 0xFFFFFFFF;
    prev_direct_snapshot.p2 = 0xFFFFFFFF;
    active_direct_debounce = 0;
    direct_recheck_pending = false;
#endif
}

/**
 * @brief Dispatch debounced matrix switch event to local queue or split interconnect.
 * @param matrix_event Pointer to the event containing row, col, split, and pressed state.
 */
void matrix_send_event(matrix_event_t *matrix_event) {
#if defined(NUM_ROWS_SPLIT) && defined(NUM_COLS_SPLIT)
#if defined(RIGHT) || defined(SPLIT_RIGHT)
    // Right half shifts its column indices to avoid collision with the left half
    matrix_event->col += SPLIT_COL_OFFSET;
#endif

    if (is_master()) {
        // Master half pushes directly to the local processing queue
        xQueueSend(matrix_queue, matrix_event, portMAX_DELAY);
    } else {
        // Slave half transmits event across UART/PIO split interconnect
        split_send_event(matrix_event);
    }
#else
    xQueueSend(matrix_queue, matrix_event, portMAX_DELAY);
#endif
}

#ifndef MATRIX_IDLE_TIMEOUT_MS
#define MATRIX_IDLE_TIMEOUT_MS (2UL * 60UL * 60UL * 1000UL) // 2 hours idle timeout
#endif

#ifndef MATRIX_IDLE_POLL_INTERVAL_MS
#define MATRIX_IDLE_POLL_INTERVAL_MS 10 // 10ms (100Hz) when idle for >= 2 hours
#endif

static TickType_t s_last_matrix_activity = 0;
static uint32_t s_active_pressed_count = 0;

/**
 * @brief Filter switch transitions and dispatch debounced events.
 */
static inline void debounce_filter(uint8_t *counter, size_t key_idx, uint8_t col, uint8_t row, bool raw_state,
                                   uint8_t *active_debounce_cnt) {
#if defined(MATRIX_SCAN_IRQ)
    (void)active_debounce_cnt;
    // Count only consecutive samples in the new state. The first sample starts
    // the debounce window and a zero-length window publishes it immediately.
    if (raw_state == get_debounced_bit(key_idx)) {
        *counter = 0;
        return;
    }
    uint8_t required = raw_state ? DEBOUNCE_SAMPLES(MATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS)
                                 : DEBOUNCE_SAMPLES(MATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS);
    if (++(*counter) < required)
        return;
    *counter = 0;
#else
    if (*counter > 0) {
        (*counter)--;
        if (*counter == 0 && active_debounce_cnt && *active_debounce_cnt > 0)
            (*active_debounce_cnt)--;
        return;
    }
    if (raw_state == get_debounced_bit(key_idx))
        return;
    *counter = DEBOUNCE_TICKS;
    if (active_debounce_cnt)
        (*active_debounce_cnt)++;
#endif

    set_debounced_bit(key_idx, raw_state);
    if (raw_state) {
        s_active_pressed_count++;
    } else if (s_active_pressed_count > 0) {
        s_active_pressed_count--;
    }
    s_last_matrix_activity = xTaskGetTickCount();
    matrix_event_t event = {.split = 0, .col = col, .row = row, .pressed = raw_state ? 1 : 0};
    matrix_send_event(&event);
}

#if (MATRIX_TYPE != DIRECT)
static inline void matrix_update_key(uint8_t col, uint8_t row, bool raw_state) {
    size_t idx = (size_t)col * NUM_ROWS + row;
    debounce_filter(&debounce_counters[col][row], idx, col, row, raw_state, NULL);
}
#endif

#if (MATRIX_TYPE == DIRECT)
static inline void matrix_update_direct_key(uint8_t key_idx, bool raw_state) {
    debounce_filter(&debounce_counters[key_idx], key_idx, key_idx, 0, raw_state, &active_direct_debounce);
    // A transition observed during lockout needs another scan even if the
    // GPIO snapshot no longer changes after the debounce counter expires.
    if (raw_state != get_debounced_bit(key_idx))
        direct_recheck_pending = true;
}
#endif

/**
 * @brief Performs a full scan of the keyboard matrix or direct pins.
 * Uses 1-cycle port snapshot to sample all sense pins simultaneously without bus overhead.
 * Employs early exit: if port snapshot is unchanged and no keys are debouncing, skips column loop.
 */
void matrix_scan(void) {
#if (MATRIX_TYPE == ROW2COL) || (MATRIX_TYPE == COL2ROW)
    for (uint32_t d = 0; d < MATRIX_NUM_DRV; ++d) {
#if MATRIX_BETWEEN_OUTPUTS_US > 0
        if (d != 0)
            hal_sleep_us(MATRIX_BETWEEN_OUTPUTS_US);
#endif
        hal_gpio_put(MATRIX_DRV_PINS[d], MATRIX_DRV_ACT);
        matrix_settle_delay();
        hal_gpio_snapshot_t snapshot = hal_gpio_snapshot();

        // Early-exit check: if snapshot is unchanged and no keys are debouncing for this drive line
        if (snapshot.p0 == prev_row_snapshots[d].p0 && snapshot.p1 == prev_row_snapshots[d].p1 &&
            snapshot.p2 == prev_row_snapshots[d].p2 && active_debounce_per_drv[d] == 0 && !matrix_recheck_pending[d]) {
            hal_gpio_put(MATRIX_DRV_PINS[d], MATRIX_DRV_IDL);
            continue;
        }

        prev_row_snapshots[d] = snapshot;
        matrix_recheck_pending[d] = false;

        for (uint32_t s = 0; s < MATRIX_NUM_SENSE; ++s) {
            bool raw = MATRIX_READ_SNAPSHOT(snapshot, MATRIX_SENSE_PINS[s]);
#if (MATRIX_TYPE == ROW2COL)
            size_t key_idx = (size_t)s * NUM_ROWS + d;
            debounce_filter(&debounce_counters[s][d], key_idx, (uint8_t)s, (uint8_t)d, raw,
                            &active_debounce_per_drv[d]);
#elif (MATRIX_TYPE == COL2ROW)
            size_t key_idx = (size_t)d * NUM_ROWS + s;
            debounce_filter(&debounce_counters[d][s], key_idx, (uint8_t)d, (uint8_t)s, raw,
                            &active_debounce_per_drv[d]);
#endif
            if (raw != get_debounced_bit(key_idx))
                matrix_recheck_pending[d] = true;
        }
        hal_gpio_put(MATRIX_DRV_PINS[d], MATRIX_DRV_IDL);
    }
#elif (MATRIX_TYPE == MH3SS2)
    for (uint32_t step = 0; step < MH3SS2_COLS_PER_ROW_BANK; ++step) {
        // Each bank has its own row inputs, so one column per bank can share a snapshot.
        for (uint32_t col = step; col < CUR_NUM_COLS; col += MH3SS2_COLS_PER_ROW_BANK) {
            hal_gpio_put(columns_gpios[col], 1);
        }
        matrix_settle_delay();
        hal_gpio_snapshot_t snapshot = hal_gpio_snapshot();

        for (uint32_t col = step; col < CUR_NUM_COLS; col += MH3SS2_COLS_PER_ROW_BANK) {
            hal_gpio_put(columns_gpios[col], 0);
        }

        for (uint32_t col = step; col < CUR_NUM_COLS; col += MH3SS2_COLS_PER_ROW_BANK) {
            uint32_t row_bank_offset = (col / MH3SS2_COLS_PER_ROW_BANK) * NUM_ROWS * MH3SS2_ROW_PINS_PER_KEY;
            for (uint32_t row = 0; row < NUM_ROWS; ++row) {
                bool raw_state = false;
                uint32_t base_pin = row_bank_offset + row * MH3SS2_ROW_PINS_PER_KEY;
                for (uint32_t pin = 0; pin < MH3SS2_ROW_PINS_PER_KEY; ++pin) {
                    uint32_t pin_idx = base_pin + pin;
                    if (pin_idx < CUR_NUM_ROWS && hal_gpio_snapshot_get(snapshot, rows_gpios[pin_idx])) {
                        raw_state = true;
                        break;
                    }
                }
                matrix_update_key((uint8_t)col, (uint8_t)row, raw_state);
            }
        }
    }
#elif (MATRIX_TYPE == DIRECT)
    hal_gpio_snapshot_t snapshot = hal_gpio_snapshot();
    if (snapshot.p0 == prev_direct_snapshot.p0 && snapshot.p1 == prev_direct_snapshot.p1 &&
        snapshot.p2 == prev_direct_snapshot.p2 && active_direct_debounce == 0 && !direct_recheck_pending) {
        return;
    }
    prev_direct_snapshot = snapshot;
    direct_recheck_pending = false;
    for (uint32_t k = 0; k < CUR_NUM_KEYS; ++k) {
        matrix_update_direct_key((uint8_t)k, DIRECT_READ_SNAPSHOT(snapshot, direct_pins[k]));
    }
#endif
}

static bool matrix_scan_paused(void) {
#ifndef SPLIT_ENABLED
    extern volatile bool usb_mounted;
    return keyboard_power_saving_enabled() && (!usb_mounted || tud_suspended());
#else
    return false;
#endif
}

#if defined(MATRIX_SCAN_IRQ)
static TaskHandle_t matrix_irq_task;

static bool matrix_wake_from_irq(void) {
    BaseType_t task_woken = pdFALSE;
    vTaskNotifyGiveFromISR(matrix_irq_task, &task_woken);
    return task_woken != pdFALSE;
}

static bool matrix_needs_scan(void) {
    if (s_active_pressed_count != 0)
        return true;
#if (MATRIX_TYPE == DIRECT)
    return direct_recheck_pending;
#else
    for (size_t i = 0; i < MATRIX_NUM_DRV; ++i) {
        if (matrix_recheck_pending[i])
            return true;
    }
    return false;
#endif
}

static void matrix_wait_for_key(void) {
#if (MATRIX_TYPE != DIRECT)
    for (size_t i = 0; i < MATRIX_NUM_DRV; ++i)
        hal_gpio_put(MATRIX_DRV_PINS[i], MATRIX_DRV_ACT);
#endif

    // Arm the whole pin group before the one-shot IRQ can disarm it.
    taskENTER_CRITICAL();
    hal_gpio_level_irq_enable(true);
    taskEXIT_CRITICAL();

#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
    while (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SCAN_INTERVAL_MS)) == 0) {
        if (matrix_scan_paused())
            break;
        encoder_scan();
    }
#else
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#endif
    taskENTER_CRITICAL();
    hal_gpio_level_irq_enable(false);
    taskEXIT_CRITICAL();

#if (MATRIX_TYPE != DIRECT)
    for (size_t i = 0; i < MATRIX_NUM_DRV; ++i)
        hal_gpio_put(MATRIX_DRV_PINS[i], MATRIX_DRV_IDL);
#if MATRIX_BETWEEN_OUTPUTS_US > 0
    hal_sleep_us(MATRIX_BETWEEN_OUTPUTS_US);
#endif
#endif
}
#endif

/**
 * @brief FreeRTOS task handling periodic matrix scanning and rotary encoders.
 */
void matrix_task(void *pvParameters) {
    (void)pvParameters;
    matrix_init();
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
    encoder_init();
#endif
    s_last_matrix_activity = xTaskGetTickCount();

#if defined(MATRIX_SCAN_IRQ)
    matrix_irq_task = xTaskGetCurrentTaskHandle();
#if (configUSE_CORE_AFFINITY == 1) && (configNUMBER_OF_CORES > 1)
    // GPIO IRQ routing on multicore targets is local to the registering core.
    vTaskCoreAffinitySet(matrix_irq_task, 1U);
#endif
    hal_gpio_level_irq_init(MATRIX_IRQ_PINS, MATRIX_IRQ_NUM_PINS, MATRIX_IRQ_ACTIVE_HIGH, matrix_wake_from_irq);
#endif

    while (1) {
        if (matrix_scan_paused()) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        matrix_scan();
#ifdef DMK_MATRIX_SCAN_OBSERVER
        extern void dmk_matrix_scan_observed(void);
        dmk_matrix_scan_observed();
#endif
#if defined(ENCODER_PINS_A) && defined(ENCODER_PINS_B)
        encoder_scan();
#endif
#if defined(MATRIX_SCAN_IRQ)
        if (matrix_needs_scan())
            vTaskDelay(pdMS_TO_TICKS(SCAN_INTERVAL_MS));
        else
            matrix_wait_for_key();
#else
        TickType_t now = xTaskGetTickCount();
        uint32_t delay_ms = SCAN_INTERVAL_MS;
        if (s_active_pressed_count == 0 && (now - s_last_matrix_activity) >= pdMS_TO_TICKS(MATRIX_IDLE_TIMEOUT_MS)) {
            delay_ms = MATRIX_IDLE_POLL_INTERVAL_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
#endif
    }
}

/**
 * @brief Check if a specific switch is currently in a debounced pressed state.
 * @param row Row index
 * @param col Column index
 * @return true if switch is pressed, false otherwise.
 */
bool matrix_is_pressed(unsigned char row, unsigned char col) {
#if (MATRIX_TYPE == ROW2COL) || (MATRIX_TYPE == COL2ROW) || (MATRIX_TYPE == MH3SS2)
    if (col < NUM_COLS && row < NUM_ROWS) {
        return get_debounced_bit((size_t)col * NUM_ROWS + row);
    }
#elif (MATRIX_TYPE == DIRECT)
    // Direct-pin events always use row zero. Reporting the same pin on every
    // row would make split snapshots create phantom remote key presses.
    if (row == 0 && col < CUR_NUM_KEYS) {
        return get_debounced_bit(col);
    }
#endif
    return false;
}
