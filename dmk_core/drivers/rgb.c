#include "rgb.h"
#include "config.h"
#include "split.h"

#ifndef RGB_LIMIT_VAL
#define RGB_LIMIT_VAL 255
#endif
#ifndef RGB_REFRESH_INTERVAL_S
#define RGB_REFRESH_INTERVAL_S 0
#endif

#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "semphr.h"
#include "task.h"
#include <string.h>

#if defined(RGB_NUM)

#if defined(configUSE_MUTEXES) && !configUSE_MUTEXES
#error "RGB requires FreeRTOS mutex support"
#endif

// External declarations for the platform-specific WS2812 driver wrapper
extern void ws2812_init(uint32_t pin, uint32_t length);
extern void ws2812_set_color(uint32_t index, uint32_t color);
extern void ws2812_show(void);

#ifdef POWER_PIN
static bool s_rgb_powered;

static void power_pin_init(void) {
    hal_gpio_init(POWER_PIN);
    hal_gpio_set_dir(POWER_PIN, true);
}

static void power_pin_set(bool on) {
    hal_gpio_put(POWER_PIN, on);
    s_rgb_powered = on;
}
#endif

// Raw pixels are persistent overlays on top of the animation frame.
static uint32_t s_overlay[RGB_NUM];
static bool s_overlay_active[RGB_NUM];
static bool s_rgb_suspended;
static uint8_t s_rgb_frame[RGB_NUM][3];
static uint8_t s_rgb_sent_frame[RGB_NUM][3];
static bool s_rgb_frame_sent;
#if RGB_REFRESH_INTERVAL_S > 0
static TickType_t s_rgb_last_send;
#endif
static StaticSemaphore_t s_rgb_mutex_storage;
static SemaphoreHandle_t s_rgb_mutex;

static void rgb_lock(void) {
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
        xSemaphoreTake(s_rgb_mutex, portMAX_DELAY);
}
static void rgb_unlock(void) {
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
        xSemaphoreGive(s_rgb_mutex);
}

// RGB configuration state
static bool rgb_enabled = true;
#ifdef RGB_DEFAULT_MODE
static uint8_t rgb_mode = RGB_DEFAULT_MODE;
#elif defined(RGB_THEMES)
static uint8_t rgb_mode = RGBLIGHT_MODE_RAINBOW_SWIRL;
#else
static uint8_t rgb_mode = RGBLIGHT_MODE_STATIC_LIGHT;
#endif
static uint8_t rgb_brightness = RGB_LIMIT_VAL;
static uint8_t rgb_hue = 0;
static uint8_t rgb_sat = 255;
static uint8_t rgb_speed = 128; // Standard default speed

#ifdef RGB_THEMES
static const uint32_t themes[][RGB_NUM] = RGB_THEMES;
static const uint8_t theme_count = sizeof(themes) / sizeof(themes[0]);
static uint8_t active_theme = 0;
#endif

#ifdef RGB_MAP
static const uint8_t rgb_map[RGB_NUM] = RGB_MAP;
#endif

/**
 * @brief Fast integer-based HSV to 0x00RRGGBB color converter.
 * @param h Hue (0..255).
 * @param s Saturation (0..255).
 * @param v Value / Brightness (0..255).
 * @return 32-bit packed RGB color.
 */
static uint32_t hsv_to_rgb(uint8_t h, uint8_t s, uint8_t v) {
    if (v > RGB_LIMIT_VAL) {
        v = RGB_LIMIT_VAL;
    }
    if (s == 0) {
        return ((uint32_t)v << 16) | ((uint32_t)v << 8) | v;
    }

    uint32_t region = h / 43;
    uint32_t remainder = (h - (region * 43)) * 6;

    uint32_t p = (v * (255 - s)) >> 8;
    uint32_t q = (v * (255 - ((s * remainder) >> 8))) >> 8;
    uint32_t t = (v * (255 - ((s * (255 - remainder)) >> 8))) >> 8;

    switch (region) {
    case 0:
        return (v << 16) | (t << 8) | p;
    case 1:
        return (q << 16) | (v << 8) | p;
    case 2:
        return (p << 16) | (v << 8) | t;
    case 3:
        return (p << 16) | (q << 8) | v;
    case 4:
        return (t << 16) | (p << 8) | v;
    default:
        return (v << 16) | (p << 8) | q;
    }
}

/**
 * @brief Set color of a specific logical LED, applying RGB_MAP physical reordering if configured.
 * @param index Logical LED index.
 * @param color 32-bit packed RGB color.
 */
static void set_led_color(uint32_t index, uint32_t color) {
    if (index >= RGB_NUM)
        return;
    if (!s_rgb_suspended && s_overlay_active[index])
        color = s_overlay[index];
#if defined(RGB_LIMIT_VAL) && (RGB_LIMIT_VAL < 255)
    uint8_t r = (color >> 16) & 0xFF;
    uint8_t g = (color >> 8) & 0xFF;
    uint8_t b = color & 0xFF;
    if (r > RGB_LIMIT_VAL)
        r = RGB_LIMIT_VAL;
    if (g > RGB_LIMIT_VAL)
        g = RGB_LIMIT_VAL;
    if (b > RGB_LIMIT_VAL)
        b = RGB_LIMIT_VAL;
    color = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
#endif
#ifndef SPLIT_RGB_OFFSET
#define SPLIT_RGB_OFFSET 0
#endif
    // The remote strip uses indices relative to SPLIT_RGB_OFFSET.
    if (index >= SPLIT_RGB_OFFSET && index - SPLIT_RGB_OFFSET < 255)
        split_set_remote_rgb((uint8_t)(index - SPLIT_RGB_OFFSET), color);
#ifdef RGB_MAP
    index = rgb_map[index];
#endif
    if (index < RGB_NUM) {
        s_rgb_frame[index][0] = (uint8_t)(color >> 16);
        s_rgb_frame[index][1] = (uint8_t)(color >> 8);
        s_rgb_frame[index][2] = (uint8_t)color;
    }
}

// Compare the final physical frame after effects, overlays and brightness limits.
static void rgb_send_frame(void) {
#ifdef POWER_PIN
    if (!s_rgb_powered)
        return;
#endif
    bool send = !s_rgb_frame_sent || memcmp(s_rgb_frame, s_rgb_sent_frame, sizeof(s_rgb_frame)) != 0;
#if RGB_REFRESH_INTERVAL_S > 0
    const TickType_t refresh_ticks = RGB_REFRESH_INTERVAL_S * configTICK_RATE_HZ;
    send |= (TickType_t)(xTaskGetTickCount() - s_rgb_last_send) >= refresh_ticks;
#endif
    if (!send)
        return;

    for (uint32_t i = 0; i < RGB_NUM; ++i) {
        const uint8_t *pixel = s_rgb_frame[i];
        uint32_t color = ((uint32_t)pixel[0] << 16) | ((uint32_t)pixel[1] << 8) | pixel[2];
        ws2812_set_color(i, color);
    }
    ws2812_show();
    memcpy(s_rgb_sent_frame, s_rgb_frame, sizeof(s_rgb_frame));
    s_rgb_frame_sent = true;
#if RGB_REFRESH_INTERVAL_S > 0
    s_rgb_last_send = xTaskGetTickCount();
#endif
}

static void set_all_leds(uint32_t color) {
    for (uint32_t i = 0; i < RGB_NUM; i++)
        set_led_color(i, s_overlay_active[i] ? s_overlay[i] : color);
}

static TaskHandle_t s_rgb_task_handle = NULL;

static inline void rgb_notify_change(void) {
    if (s_rgb_task_handle != NULL) {
        xTaskNotifyGive(s_rgb_task_handle);
    }
}

void rgb_set_pixel_raw(uint32_t index, uint32_t color) {
    if (index >= RGB_NUM)
        return;
    rgb_lock();
    if (s_overlay_active[index] && s_overlay[index] == color) {
        rgb_unlock();
        return;
    }
    s_overlay[index] = color;
    s_overlay_active[index] = true;
    set_led_color(index, color);
    rgb_unlock();
    rgb_notify_change();
}

void rgb_clear_pixel_raw(uint32_t index) {
    if (index >= RGB_NUM)
        return;
    rgb_lock();
    s_overlay_active[index] = false;
    rgb_unlock();
    rgb_notify_change();
}

void rgb_show(void) {
    rgb_lock();
    if (!s_rgb_suspended)
        rgb_send_frame();
    rgb_unlock();
}

/**
 * @brief Initialize power gating pin and WS2812 driver hardware (PIO/SPI/PWM/Timer).
 */
void rgb_init(void) {
    s_rgb_mutex = xSemaphoreCreateMutexStatic(&s_rgb_mutex_storage);
    if (rgb_brightness > RGB_LIMIT_VAL) {
        rgb_brightness = RGB_LIMIT_VAL;
    }
#ifdef POWER_PIN
    power_pin_init();
    // Power the LED strip immediately so ws2812_init has stable VCC
    power_pin_set(true);
#endif
#ifdef RGB_PIN
    ws2812_init(RGB_PIN, RGB_NUM);
#endif
}

static uint32_t animation_tick = 0;
static uint32_t step_accum = 0;

/**
 * @brief FreeRTOS task rendering active RGB animation effects (Rainbow, Breathing, Swirl, etc.).
 */
void rgb_task(void *pvParameters) {
    (void)pvParameters;
    s_rgb_task_handle = xTaskGetCurrentTaskHandle();

    while (1) {
        rgb_lock();
        if (s_rgb_suspended) {
            rgb_unlock();
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
#ifdef POWER_PIN
        if (rgb_enabled && rgb_mode != 0 && !s_rgb_powered) {
            power_pin_set(true);
            s_rgb_frame_sent = false;
        }
#endif
        if (rgb_enabled && rgb_mode != 0) {
            // Scale tick progression based on speed, clamped to minimum 16 to
            // prevent animation freeze from a zero-speed value in EEPROM
            uint8_t speed = rgb_speed;
            if (speed < 16)
                speed = 16;
            step_accum += speed;
            uint32_t ticks_to_advance = step_accum / 128;
            step_accum %= 128;
            animation_tick += ticks_to_advance;

            switch (rgb_mode) {
            case RGBLIGHT_MODE_STATIC_LIGHT:
                set_all_leds(hsv_to_rgb(rgb_hue, rgb_sat, rgb_brightness));
                break;

            case RGBLIGHT_MODE_BREATHING: {
                uint8_t breath_step = (animation_tick / 4) & 0xFF;
                uint8_t duty = (breath_step < 128) ? (breath_step * 2) : ((255 - breath_step) * 2);
                uint8_t breathing_brightness = ((uint32_t)duty * duty * rgb_brightness) >> 16;
                set_all_leds(hsv_to_rgb(rgb_hue, rgb_sat, breathing_brightness));
                break;
            }

            case RGBLIGHT_MODE_RAINBOW_MOOD:
                set_all_leds(hsv_to_rgb((animation_tick / 8) & 0xFF, rgb_sat, rgb_brightness));
                break;

            case RGBLIGHT_MODE_RAINBOW_SWIRL: {
                // Rainbow Swirl Mode (gradient color wheel moving across the strip)
                uint8_t base_hue = (animation_tick / 4) & 0xFF;
                for (uint32_t i = 0; i < RGB_NUM; i++) {
                    uint8_t hue = (base_hue + (i * 256 / RGB_NUM)) & 0xFF;
                    uint32_t color = hsv_to_rgb(hue, rgb_sat, rgb_brightness);
                    set_led_color(i, s_overlay_active[i] ? s_overlay[i] : color);
                }
                break;
            }

            case RGBLIGHT_MODE_SNAKE: {
// Snake Mode (wrapping block of LEDs moving along the strip)
#define SNAKE_LENGTH 4
                uint32_t head = (animation_tick / 8) % RGB_NUM;
                for (uint32_t i = 0; i < RGB_NUM; i++) {
                    bool is_snake = false;
                    uint8_t intensity = 0;
                    for (uint32_t j = 0; j < SNAKE_LENGTH; j++) {
                        uint32_t pos = (head + RGB_NUM - j) % RGB_NUM;
                        if (i == pos) {
                            is_snake = true;
                            intensity = rgb_brightness * (SNAKE_LENGTH - j) / SNAKE_LENGTH;
                            break;
                        }
                    }
                    if (is_snake) {
                        set_led_color(i, hsv_to_rgb(rgb_hue, rgb_sat, intensity));
                    } else {
                        set_led_color(i, 0);
                    }
                }
                break;
            }

            case RGBLIGHT_MODE_KNIGHT: {
                // Knight Rider Scanner Mode
                uint32_t period = (RGB_NUM > 1) ? (RGB_NUM - 1) * 2 : 1;
                uint32_t step = (animation_tick / 8) % period;
                uint32_t scanner_pos = (step < RGB_NUM) ? step : (period - step);

                for (uint32_t i = 0; i < RGB_NUM; i++) {
                    if (i == scanner_pos) {
                        set_led_color(i, hsv_to_rgb(rgb_hue, rgb_sat, rgb_brightness));
                    } else if (i == scanner_pos + 1 || (scanner_pos > 0 && i == scanner_pos - 1)) {
                        set_led_color(i, hsv_to_rgb(rgb_hue, rgb_sat, rgb_brightness / 2));
                    } else if (i == scanner_pos + 2 || (scanner_pos > 1 && i == scanner_pos - 2)) {
                        set_led_color(i, hsv_to_rgb(rgb_hue, rgb_sat, rgb_brightness / 4));
                    } else {
                        set_led_color(i, 0);
                    }
                }
                break;
            }

            case RGBLIGHT_MODE_CHRISTMAS: {
                // Christmas Mode (alternating red and green colors)
                uint8_t swap = (animation_tick / 32) & 1;
                for (uint32_t i = 0; i < RGB_NUM; i++) {
                    uint8_t color_type = (i + swap) & 1;
                    if (color_type == 0) {
                        set_led_color(i, hsv_to_rgb(0, 255, rgb_brightness)); // Red
                    } else {
                        set_led_color(i, hsv_to_rgb(85, 255, rgb_brightness)); // Green
                    }
                }
                break;
            }

            case RGBLIGHT_MODE_STATIC_GRADIENT: {
                // Static Gradient Mode
                for (uint32_t i = 0; i < RGB_NUM; i++) {
                    uint8_t hue = (rgb_hue + (i * 256 / RGB_NUM)) & 0xFF;
                    set_led_color(i, hsv_to_rgb(hue, rgb_sat, rgb_brightness));
                }
                break;
            }

#ifdef RGB_THEMES
            case 100: {
                // Theme Mode
                for (uint32_t i = 0; i < RGB_NUM; i++) {
                    uint32_t color = themes[active_theme][i];
                    uint8_t brightness = rgb_brightness;
                    if (brightness > RGB_LIMIT_VAL) {
                        brightness = RGB_LIMIT_VAL;
                    }
                    uint8_t r = ((color >> 16) & 0xFF) * brightness / 255;
                    uint8_t g = ((color >> 8) & 0xFF) * brightness / 255;
                    uint8_t b = (color & 0xFF) * brightness / 255;
                    uint32_t adjusted = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
                    set_led_color(i, adjusted);
                }
                break;
            }
#endif

            default:
                break;
            }
            for (uint32_t i = 0; i < RGB_NUM; ++i)
                if (s_overlay_active[i])
                    set_led_color(i, s_overlay[i]);
        } else {
            set_all_leds(0);
        }
        rgb_send_frame();
#ifdef POWER_PIN
        if (s_rgb_powered && (!rgb_enabled || rgb_mode == 0))
            power_pin_set(false);
#endif
        rgb_unlock();

        bool is_static = !rgb_enabled || (rgb_mode == 0) || (rgb_mode == RGBLIGHT_MODE_STATIC_LIGHT) ||
                         (rgb_mode == RGBLIGHT_MODE_STATIC_GRADIENT)
#ifdef RGB_THEMES
                         || (rgb_mode == 100)
#endif
            ;

        uint32_t notified;
        if (is_static) {
#if RGB_REFRESH_INTERVAL_S > 0
            notified = ulTaskNotifyTake(pdTRUE, RGB_REFRESH_INTERVAL_S * configTICK_RATE_HZ);
#else
            notified = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#endif
        } else {
            // Animated mode: run at 50fps (20ms delay), but wake up early if setting changes
            notified = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        }
#if defined(NUM_ROWS_SPLIT) && defined(NUM_COLS_SPLIT)
        if (notified && !is_master()) {
            // Collect successive split pixels before rendering the strip.
            vTaskDelay(pdMS_TO_TICKS(20));
            ulTaskNotifyTake(pdTRUE, 0);
        }
#else
        (void)notified;
#endif
    }
}

void rgb_toggle(void) {
    rgb_enabled = !rgb_enabled;
    if (rgb_enabled) {
#ifdef RGB_THEMES
        rgb_mode = 100;
#else
        rgb_mode = RGBLIGHT_MODE_STATIC_LIGHT;
#endif
    } else {
        rgb_mode = 0;
    }
    rgb_notify_change();
}

static const uint8_t rgb_modes[] = {RGBLIGHT_MODE_STATIC_LIGHT,
                                    RGBLIGHT_MODE_BREATHING,
                                    RGBLIGHT_MODE_RAINBOW_MOOD,
                                    RGBLIGHT_MODE_RAINBOW_SWIRL,
                                    RGBLIGHT_MODE_SNAKE,
                                    RGBLIGHT_MODE_KNIGHT,
                                    RGBLIGHT_MODE_CHRISTMAS,
                                    RGBLIGHT_MODE_STATIC_GRADIENT
#ifdef RGB_THEMES
                                    ,
                                    100
#endif
};

static uint8_t step_rgb_mode(uint8_t cur, int8_t dir) {
    size_t n = sizeof(rgb_modes) / sizeof(rgb_modes[0]);
    for (size_t i = 0; i < n; i++) {
        if (rgb_modes[i] == cur) {
            return rgb_modes[(i + dir + n) % n];
        }
    }
    return rgb_modes[0];
}
#define get_next_mode(cur) step_rgb_mode(cur, 1)
#define get_prev_mode(cur) step_rgb_mode(cur, -1)

void rgb_next_theme(void) {
#ifdef RGB_THEMES
    if (rgb_mode == 100) {
        // If in theme mode, cycle through the actual custom themes
        active_theme = (active_theme + 1) % theme_count;
        if (active_theme == 0) {
            // Once we wrap around themes, go to the next general mode
            rgb_mode = get_next_mode(100);
        }
    } else {
        rgb_mode = get_next_mode(rgb_mode);
    }
#else
    rgb_mode = get_next_mode(rgb_mode);
#endif
    rgb_enabled = true;
    rgb_notify_change();
}

void rgb_prev_theme(void) {
#ifdef RGB_THEMES
    if (rgb_mode == 100) {
        if (active_theme == 0) {
            // Transition back to previous general mode
            rgb_mode = get_prev_mode(100);
        } else {
            active_theme--;
        }
    } else {
        uint8_t prev = get_prev_mode(rgb_mode);
        if (prev == 100) {
            active_theme = theme_count - 1;
        }
        rgb_mode = prev;
    }
#else
    rgb_mode = get_prev_mode(rgb_mode);
#endif
    rgb_enabled = true;
    rgb_notify_change();
}

void rgb_reset_default(void) {
    rgb_enabled = true;
#ifdef RGB_DEFAULT_MODE
    rgb_mode = RGB_DEFAULT_MODE;
#elif defined(RGB_THEMES)
    rgb_mode = RGBLIGHT_MODE_RAINBOW_SWIRL;
#else
    rgb_mode = RGBLIGHT_MODE_STATIC_LIGHT;
#endif
#ifdef RGB_THEMES
    active_theme = 0;
#endif
    rgb_brightness = RGB_LIMIT_VAL;
    rgb_hue = 0;
    rgb_sat = 255;
    rgb_speed = 128;
    rgb_notify_change();
}

// --- Getters and setters for Vial ---
void rgb_set_enabled(bool enabled) {
    rgb_enabled = enabled;
    if (!enabled) {
        rgb_mode = 0;
    } else if (rgb_mode == 0) {
#ifdef RGB_THEMES
        rgb_mode = 100;
#else
        rgb_mode = RGBLIGHT_MODE_STATIC_LIGHT;
#endif
    }
    rgb_notify_change();
}

bool rgb_get_enabled(void) {
    return rgb_enabled;
}

void rgb_set_mode(uint8_t mode) {
    if (mode == 0) {
        rgb_enabled = false;
        rgb_mode = 0;
    } else {
        rgb_enabled = true;
        rgb_mode = mode;
    }
    rgb_notify_change();
}

uint8_t rgb_get_mode(void) {
    return rgb_enabled ? rgb_mode : 0;
}

void rgb_set_brightness(uint8_t brightness) {
    if (brightness > RGB_LIMIT_VAL) {
        rgb_brightness = RGB_LIMIT_VAL;
    } else {
        rgb_brightness = brightness;
    }
    rgb_notify_change();
}

uint8_t rgb_get_brightness(void) {
    return rgb_brightness;
}

void rgb_set_speed(uint8_t speed) {
    rgb_speed = speed;
    rgb_notify_change();
}

uint8_t rgb_get_speed(void) {
    return rgb_speed;
}

void rgb_set_color(uint8_t hue, uint8_t sat) {
    rgb_hue = hue;
    rgb_sat = sat;
    rgb_mode = RGBLIGHT_MODE_STATIC_LIGHT; // Override active mode to Solid color
    rgb_notify_change();
}

uint8_t rgb_get_hue(void) {
    return rgb_hue;
}

uint8_t rgb_get_sat(void) {
    return rgb_sat;
}

void rgb_increase_hue(void) {
    rgb_hue = (rgb_hue + 8) & 0xFF;
    rgb_notify_change();
}

void rgb_decrease_hue(void) {
    rgb_hue = (rgb_hue - 8) & 0xFF;
    rgb_notify_change();
}

void rgb_increase_sat(void) {
    rgb_sat = (rgb_sat > 255 - 17) ? 255 : (rgb_sat + 17);
    rgb_notify_change();
}

void rgb_decrease_sat(void) {
    rgb_sat = (rgb_sat < 17) ? 0 : (rgb_sat - 17);
    rgb_notify_change();
}

void rgb_increase_val(void) {
    uint8_t limit = RGB_LIMIT_VAL;
    rgb_brightness = (rgb_brightness > limit - 17) ? limit : (rgb_brightness + 17);
    rgb_notify_change();
}

void rgb_decrease_val(void) {
    rgb_brightness = (rgb_brightness < 17) ? 0 : (rgb_brightness - 17);
    rgb_notify_change();
}

void rgb_increase_speed(void) {
    rgb_speed = (rgb_speed > 255 - 16) ? 255 : (rgb_speed + 16);
    rgb_notify_change();
}

void rgb_decrease_speed(void) {
    rgb_speed = (rgb_speed < 16) ? 0 : (rgb_speed - 16);
    rgb_notify_change();
}

void rgb_get_config(uint8_t *dest) {
    dest[0] = rgb_enabled ? 1 : 0;
    dest[1] = rgb_mode;
    dest[2] = rgb_brightness;
    dest[3] = rgb_speed;
    dest[4] = rgb_hue;
    dest[5] = rgb_sat;
#ifdef RGB_THEMES
    dest[6] = active_theme;
#else
    dest[6] = 0;
#endif
    dest[7] = 0; // padding
}

void rgb_set_config(const uint8_t *src) {
    rgb_enabled = (src[0] != 0);
    rgb_mode = src[1];
    rgb_set_brightness(src[2]);
    rgb_speed = src[3];
    rgb_hue = src[4];
    rgb_sat = src[5];
#ifdef RGB_THEMES
    active_theme = src[6];
#endif
    rgb_notify_change();
}

void rgb_suspend(void) {
    rgb_lock();
    if (s_rgb_suspended) {
        rgb_unlock();
        return;
    }
    s_rgb_suspended = true;
    memset(s_rgb_frame, 0, sizeof(s_rgb_frame));
    for (uint32_t i = 0; i < RGB_NUM; ++i) {
        set_led_color(i, 0);
    }
    s_rgb_frame_sent = false;
    rgb_send_frame();
#ifdef POWER_PIN
    power_pin_set(false);
#endif
    rgb_unlock();
}

void rgb_resume(void) {
    rgb_lock();
    if (!s_rgb_suspended) {
        rgb_unlock();
        return;
    }
    s_rgb_suspended = false;
    s_rgb_frame_sent = false;
#ifdef POWER_PIN
    power_pin_set(true);
#endif
    rgb_unlock();
    rgb_notify_change();
}

#endif // defined(RGB_NUM)
