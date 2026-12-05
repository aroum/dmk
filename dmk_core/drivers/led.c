#define LED_C_SRC 1
#include "led.h"
#include "FreeRTOS.h"
#include "config.h"
#include "hal_gpio.h"
#include "hooks.h"
#include "split.h"
#include "task.h"

static bool s_led_suspended;
#ifdef LED_ACTIVITY_PIN
static bool s_activity_initialized;
static uint32_t s_active_keys_count;
#endif

#ifdef LED_PINS
// Physical LED pin mapping table
static const pin_t led_pins[] = LED_PINS;
#define LED_COUNT (sizeof(led_pins) / sizeof(led_pins[0]))
static uint8_t s_led_output_mask;
static bool s_led_output_state[LED_COUNT];
static bool s_remote_output_control;
static void led_write_index(unsigned index, bool on) {
    if (index >= LED_COUNT)
        return;
    bool running = xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED;
    if (running)
        taskENTER_CRITICAL();
    if (s_remote_output_control) {
        if (!is_master()) {
            if (running)
                taskEXIT_CRITICAL();
            return;
        }
        s_remote_output_control = false;
    }
    s_led_output_state[index] = on;
    hal_gpio_put(led_pins[index], on && !s_led_suspended);
    if (index < 8) {
        if (on)
            s_led_output_mask |= (uint8_t)(1u << index);
        else
            s_led_output_mask &= (uint8_t)~(1u << index);
        split_set_remote_leds(s_led_suspended ? 0 : s_led_output_mask);
    }
    if (running)
        taskEXIT_CRITICAL();
}
#endif

static inline void led_write_debug(bool state) {
#if defined(LED_PINS) && defined(LED_DEBUG)
    if (LED_DEBUG < LED_COUNT) {
        led_write_index(LED_DEBUG, state);
    }
#else
    (void)state;
#endif
}

extern volatile bool usb_mounted;

static TickType_t last_toggle_time = 0;
static bool led_heartbeat_state = false;

/**
 * @brief Initialize configured status and lock LED GPIO pins as outputs.
 */
void led_init(void) {
#ifdef LED_PINS
    for (uint32_t i = 0; i < LED_COUNT; i++) {
        hal_gpio_init(led_pins[i]);
        hal_gpio_set_dir(led_pins[i], true); // Output
        led_write_index(i, false);           // Default off
    }
#endif
}

/**
 * @brief Turn on debug LED.
 */
void led_on(void) {
    led_write_debug(true);
}

/**
 * @brief Turn off debug LED.
 */
void led_off(void) {
    led_write_debug(false);
}

/**
 * @brief Periodic update called from keyboard loop to service debug heartbeat.
 */
void led_update(TickType_t now) {
#if defined(LED_PINS) && defined(LED_DEBUG)
    if (LED_DEBUG >= LED_COUNT) {
        return;
    }

    // Heartbeat toggle: 250ms when USB mounted, 1000ms when disconnected
    TickType_t interval = usb_mounted ? pdMS_TO_TICKS(250) : pdMS_TO_TICKS(1000);
    if ((now - last_toggle_time) >= interval) {
        last_toggle_time = now;
        led_heartbeat_state = !led_heartbeat_state;
        led_write_index(LED_DEBUG, led_heartbeat_state);
    }
#else
    (void)now;
#endif
}

/**
 * @brief Determine earliest wakeup deadline needed by LED subsystem.
 * @param now Current FreeRTOS tick count.
 * @return Next timeout in ticks, or portMAX_DELAY if no LED animations/timers active.
 */
TickType_t led_check_timeouts(TickType_t now) {
#if defined(LED_PINS) && defined(LED_DEBUG)
    if (LED_DEBUG >= LED_COUNT) {
        return portMAX_DELAY;
    }
    TickType_t interval = usb_mounted ? pdMS_TO_TICKS(250) : pdMS_TO_TICKS(1000);
    TickType_t elapsed = now - last_toggle_time;
    if (elapsed >= interval) {
        return 1;
    }
    return (interval - elapsed);
#else
    (void)now;
    return portMAX_DELAY;
#endif
}

// Apply explicit physical output values received from the other half.
void led_set_output_mask(uint8_t mask) {
#ifdef LED_PINS
    taskENTER_CRITICAL();
    s_remote_output_control = true;
    s_led_output_mask = mask;
    for (uint32_t i = 0; i < LED_COUNT && i < 8; ++i) {
        s_led_output_state[i] = (mask & (1u << i)) != 0;
        hal_gpio_put(led_pins[i], s_led_output_state[i] && !s_led_suspended);
    }
    taskEXIT_CRITICAL();
#else
    (void)mask;
#endif
}

/**
 * @brief Update host keyboard lock LEDs (Num Lock, Caps Lock, Scroll Lock, Compose, Kana).
 * @param state Host HID LED indicator bitmask.
 */
void led_set_hid_state(uint8_t state) {
#ifdef LED_PINS
#ifdef LED_HID_NUM_LOCK
    if (LED_HID_NUM_LOCK < LED_COUNT) {
        led_write_index(LED_HID_NUM_LOCK, (state & 0x01) ? true : false);
    }
#endif
#ifdef LED_HID_CAPS_LOCK
    if (LED_HID_CAPS_LOCK < LED_COUNT) {
        led_write_index(LED_HID_CAPS_LOCK, (state & 0x02) ? true : false);
    }
#endif
#ifdef LED_HID_SCROLL_LOCK
    if (LED_HID_SCROLL_LOCK < LED_COUNT) {
        led_write_index(LED_HID_SCROLL_LOCK, (state & 0x04) ? true : false);
    }
#endif
#ifdef LED_HID_COMPOSE
    if (LED_HID_COMPOSE < LED_COUNT) {
        led_write_index(LED_HID_COMPOSE, (state & 0x08) ? true : false);
    }
#endif
#ifdef LED_HID_KANA
    if (LED_HID_KANA < LED_COUNT) {
        led_write_index(LED_HID_KANA, (state & 0x10) ? true : false);
    }
#endif
#endif
    hooks_dispatch_hid_led_change(state);
}

void led_activity(bool pressed) {
#ifdef LED_ACTIVITY_PIN
    taskENTER_CRITICAL();
    if (!s_activity_initialized) {
        hal_gpio_init(LED_ACTIVITY_PIN);
        hal_gpio_set_dir(LED_ACTIVITY_PIN, true);
        hal_gpio_put(LED_ACTIVITY_PIN, false);
        s_activity_initialized = true;
    }
    if (pressed) {
        s_active_keys_count++;
    } else if (s_active_keys_count > 0) {
        s_active_keys_count--;
    }
    hal_gpio_put(LED_ACTIVITY_PIN, s_active_keys_count > 0 && !s_led_suspended);
    taskEXIT_CRITICAL();
#else
    (void)pressed;
#endif
}

void led_suspend(void) {
    taskENTER_CRITICAL();
    s_led_suspended = true;
#ifdef LED_PINS
    for (uint32_t i = 0; i < LED_COUNT; ++i) {
        hal_gpio_put(led_pins[i], false);
    }
    split_set_remote_leds(0);
#endif
#ifdef LED_ACTIVITY_PIN
    if (s_activity_initialized)
        hal_gpio_put(LED_ACTIVITY_PIN, false);
#endif
    taskEXIT_CRITICAL();
}

void led_resume(void) {
    taskENTER_CRITICAL();
    s_led_suspended = false;
#ifdef LED_PINS
    for (uint32_t i = 0; i < LED_COUNT; ++i) {
        hal_gpio_put(led_pins[i], s_led_output_state[i]);
    }
    if (!s_remote_output_control)
        split_set_remote_leds(s_led_output_mask);
#endif
#ifdef LED_ACTIVITY_PIN
    if (s_activity_initialized)
        hal_gpio_put(LED_ACTIVITY_PIN, s_active_keys_count > 0);
#endif
    taskEXIT_CRITICAL();
}
