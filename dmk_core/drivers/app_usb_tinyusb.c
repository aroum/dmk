#include "app_usb_hid.h"
#include "config.h"
#include "keyboard.h"
#include "led.h"
#include "rgb.h"
#include "usb.h"
#ifdef DMK_USB_REPORT_TRACKING
#include "hooks.h"
#endif

#include "FreeRTOS.h"
#include "device/dcd.h"
#include "queue.h"
#include "task.h"
#include "task_internal.h"
#include "tusb.h"
#include "usb_report_diag.h"
#if __has_include("dmk_platform_usb.h")
#include "dmk_platform_usb.h"
#endif
#if defined(HHKB_HYBRID)
#define DMK_USB_ON_BATTERY hhkb_hybrid_on_battery
#endif

__attribute__((weak)) void platform_usb_hw_init(void) {}
__attribute__((weak)) void platform_usb_stack_init(void) {
    tusb_init();
}
__attribute__((weak)) void platform_usb_irq_init(void) {}
__attribute__((weak)) void platform_usb_yield_from_isr(BaseType_t woken) {
    portYIELD_FROM_ISR(woken);
}
__attribute__((weak)) void platform_usb_midi_poll(void) {
#ifdef MIDI_USB
    extern void tud_midi_rx_cb(uint8_t itf);
    while (tud_midi_available()) {
        tud_midi_rx_cb(0);
    }
#endif
}

static TaskHandle_t s_usb_task_handle = NULL;

#ifndef KEYBOARD_REPORT_QUEUE_LENGTH
#define KEYBOARD_REPORT_QUEUE_LENGTH 32
#endif
typedef struct {
    uint8_t report_id;
    USB_HID_KeyboardReport_TypeDef keyboard;
    uint16_t consumer;
#ifdef DMK_USB_REPORT_TRACKING
    dmk_usb_report_tracking_t tracking;
#endif
} queued_key_report_t;
#ifdef DMK_USB_REPORT_TRACKING
static dmk_usb_report_tracking_t s_inflight_tracking;

void usb_keyboard_report_complete(bool sent) {
    dmk_usb_report_tracking_t tracking = s_inflight_tracking;
    s_inflight_tracking = (dmk_usb_report_tracking_t){0};
    if (tracking.done)
        tracking.done(tracking.token, sent);
}
#endif
static StaticQueue_t s_keyboard_queue_control;
static uint8_t s_keyboard_queue_storage[KEYBOARD_REPORT_QUEUE_LENGTH * sizeof(queued_key_report_t)];
static QueueHandle_t s_keyboard_queue;
static USB_HID_KeyboardReport_TypeDef s_latest_keyboard_report = {.ReportID = 1};
static uint16_t s_latest_consumer;

#ifndef KEYBOARD_REPORT_ENQUEUE_TRIES
#define KEYBOARD_REPORT_ENQUEUE_TRIES 8
#endif
static volatile bool s_resync_pending;
#if defined(HHKB_USB_REPORT_DIAGNOSTICS) || defined(HHKB_SCAN_DIAGNOSTICS)
extern bool hhkb_get_debug_flag(uint8_t flag);
#endif
#ifdef HHKB_USB_REPORT_DIAGNOSTICS
static usb_report_diag_t s_report_diag;
void usb_report_diag_snapshot(usb_report_diag_t *out) {
    taskENTER_CRITICAL();
    *out = s_report_diag;
    out->queued = s_keyboard_queue ? uxQueueMessagesWaiting(s_keyboard_queue) : 0;
    taskEXIT_CRITICAL();
}
// TinyUSB calls this after a HID IN report completes, not for arbitrary endpoints.
void usb_report_diag_complete(uint8_t instance, uint8_t const *report, uint16_t len) {
    if (instance == 0 && len && (report[0] == 1 || report[0] == 2) && hhkb_get_debug_flag(1U << 4))
        ++s_report_diag.completed;
}
#endif

// Optional hooks (HHKB SOF-locked scan overrides these).
__attribute__((weak)) void usb_keyboard_report_armed(void) {}
__attribute__((weak)) void usb_xfer_complete_from_isr(void) {}

// Resend current states after reconnect, even if no new event occurs.
void USB_HID_ResyncKeyboard(void) {
    if (!s_keyboard_queue)
        return;
    taskENTER_CRITICAL();
#ifdef DMK_USB_REPORT_TRACKING
    s_inflight_tracking = (dmk_usb_report_tracking_t){0};
    hooks_dispatch_usb_keyboard_reset();
#endif
    queued_key_report_t keyboard = {.report_id = 1, .keyboard = s_latest_keyboard_report};
    queued_key_report_t consumer = {.report_id = 2, .consumer = s_latest_consumer};
    // Keep reset and both nonblocking sends atomic with queue producers.
    xQueueReset(s_keyboard_queue);
    xQueueSend(s_keyboard_queue, &keyboard, 0);
    xQueueSend(s_keyboard_queue, &consumer, 0);
    taskEXIT_CRITICAL();
}

static void usb_keyboard_flush(void) {
    queued_key_report_t report;
    if (s_resync_pending && s_keyboard_queue && uxQueueMessagesWaiting(s_keyboard_queue) == 0) {
        s_resync_pending = false;
#ifdef HHKB_USB_REPORT_DIAGNOSTICS
        if (hhkb_get_debug_flag(1U << 4))
            ++s_report_diag.resync;
#endif
        USB_HID_ResyncKeyboard();
    }
    if (!s_keyboard_queue || !tud_mounted() || tud_suspended() || !tud_hid_ready() ||
        xQueuePeek(s_keyboard_queue, &report, 0) != pdTRUE)
        return;
    bool sent = report.report_id == 1 ? tud_hid_keyboard_report(1, report.keyboard.Modifier, report.keyboard.Keycodes)
                                      : tud_hid_report(2, &report.consumer, sizeof(report.consumer));
#ifdef HHKB_USB_REPORT_DIAGNOSTICS
    if (hhkb_get_debug_flag(1U << 4)) {
        if (sent)
            ++s_report_diag.submitted;
        else
            ++s_report_diag.busy;
    }
#endif
    if (sent) {
#ifdef DMK_USB_REPORT_TRACKING
        s_inflight_tracking = report.tracking;
#endif
        if (report.report_id == 1)
            usb_keyboard_report_armed();
        xQueueReceive(s_keyboard_queue, &report, 0);
    }
}

static bool usb_enqueue_key_report(const queued_key_report_t *report) {
    if (tud_suspended()) {
        // Issue USB Remote Wakeup when power saving is off or the host armed remote wakeup.
        if (!keyboard_power_saving_enabled() || usb_remote_wakeup_enabled()) {
            tud_remote_wakeup();
        }
    }
    for (unsigned tries = 0; tries < KEYBOARD_REPORT_ENQUEUE_TRIES && tud_mounted() && !tud_suspended(); tries++) {
        if (xQueueSend(s_keyboard_queue, report, pdMS_TO_TICKS(1)) == pdTRUE) {
            if (s_usb_task_handle)
                xTaskNotifyGive(s_usb_task_handle);
            return true;
        }
    }
#ifdef DMK_USB_REPORT_TRACKING
    if (report->tracking.done)
        report->tracking.done(report->tracking.token, false);
#endif
    if (tud_mounted() && !tud_suspended()) {
        // Host stopped polling: drop and resend the latest full state later.
#ifdef HHKB_USB_REPORT_DIAGNOSTICS
        if (hhkb_get_debug_flag(1U << 4))
            ++s_report_diag.dropped;
#endif
        s_resync_pending = true;
        if (s_usb_task_handle)
            xTaskNotifyGive(s_usb_task_handle);
        return false;
    }
    return true;
}

static StaticTask_t s_usb_task_tcb;
static StackType_t s_usb_task_stack[512];

void tud_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr) {
    (void)rhport;
    if (in_isr && eventid == DCD_EVENT_XFER_COMPLETE)
        usb_xfer_complete_from_isr();
    if (s_usb_task_handle == NULL) {
        return;
    }
    if (in_isr) {
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        vTaskNotifyGiveFromISR(s_usb_task_handle, &xHigherPriorityTaskWoken);
        platform_usb_yield_from_isr(xHigherPriorityTaskWoken);
    } else {
        xTaskNotifyGive(s_usb_task_handle);
    }
}

static void usb_device_task(void *param) {
    (void)param;
    s_usb_task_handle = xTaskGetCurrentTaskHandle();
#ifndef USB_NO_HOST_SUSPEND_MS
#define USB_NO_HOST_SUSPEND_MS 0
#endif
    TickType_t last_mounted = xTaskGetTickCount();
    bool no_host_suspended = false;
#ifdef DMK_USB_ON_BATTERY
    bool battery_usb_off = false;
#endif
    while (1) {
#ifdef HHKB_SCAN_DIAGNOSTICS
        bool measure_usb_work = hhkb_get_debug_flag(1U << 2);
        TickType_t work_start = measure_usb_work ? xTaskGetTickCount() : 0;
#endif
#ifdef DMK_USB_ON_BATTERY
        // Only the USB owner task may tear down/recreate the TinyUSB stack.
        if (DMK_USB_ON_BATTERY() && !battery_usb_off) {
            // VBUS detection is external on this board. Publish detach before
            // deinit so mounted/ready state and callbacks cannot remain stale.
            dcd_int_disable(0);
            dcd_event_bus_signal(0, DCD_EVENT_UNPLUGGED, false);
            tud_task_ext(0, false);
            tud_deinit(0);
            dmk_usb_platform_disable();
            battery_usb_off = true;
            led_resume();
            rgb_resume();
        } else if (!DMK_USB_ON_BATTERY() && battery_usb_off) {
            // Some platforms restore the USB clock from the matrix task.
            if (!dmk_usb_platform_clock_ready()) {
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1));
                continue;
            }
            dmk_usb_platform_enable();
            tud_init(0);
            battery_usb_off = false;
        }
        if (!battery_usb_off)
#endif
            tud_task_ext(0, false);
#ifdef HHKB_HYBRID
        bool allow_no_host_sleep = !hhkb_hybrid_on_battery() && !hhkb_hybrid_output_bluetooth();
#else
        bool allow_no_host_sleep = true;
#endif
        if (tud_mounted()) {
            last_mounted = xTaskGetTickCount();
            no_host_suspended = false;
        } else if (allow_no_host_sleep && !no_host_suspended &&
                   (keyboard_power_saving_enabled() ||
                    (USB_NO_HOST_SUSPEND_MS > 0 &&
                     (TickType_t)(xTaskGetTickCount() - last_mounted) >= pdMS_TO_TICKS(USB_NO_HOST_SUSPEND_MS)))) {
            led_suspend();
            rgb_suspend();
            no_host_suspended = true;
        } else if (!allow_no_host_sleep && no_host_suspended) {
            led_resume();
            rgb_resume();
            no_host_suspended = false;
        }
        usb_keyboard_flush();
        platform_usb_midi_poll();
        if (!keyboard_paranoid_mode()) {
#ifdef DMK_USB_HID_EXTENSION_TASK
            DMK_USB_HID_EXTENSION_TASK();
#endif
#ifdef VIAL
            extern void vial_flush_pending_report(void);
            extern void vial_eeprom_task(void);
            vial_flush_pending_report();
            vial_eeprom_task();
#endif
#ifdef DEBUG_CONSOLE_ENABLE
            extern void vial_diag_task(void);
            vial_diag_task();
            extern void debug_console_flush(void);
#ifdef DMK_USB_REPORT_TRACKING
            hooks_dispatch_usb_console_poll();
#endif
            debug_console_flush();
#endif
        }
#ifdef HHKB_SCAN_DIAGNOSTICS
        TickType_t work_ticks = measure_usb_work ? xTaskGetTickCount() - work_start : 0;
        if (measure_usb_work && work_ticks >= pdMS_TO_TICKS(20)) {
            extern void debug_console_printf(const char *, ...);
            debug_console_printf("[CFG] USB work=%lu ms\r\n", (unsigned long)(work_ticks * portTICK_PERIOD_MS));
        }
#endif
        // TinyUSB events wake this task immediately, including during enumeration.
        // Endpoint completions and producers notify us; an idle HHKB needs only
        // the diagnostic/host-presence heartbeat. Keep servicing EEPROM writes.
        TickType_t wait = pdMS_TO_TICKS(tud_mounted() ? 2 : 1000);
#if defined(VIAL) && defined(HHKB_COMPACT_STORAGE)
        extern TickType_t vial_eeprom_poll_interval(void);
        wait = vial_eeprom_poll_interval();
#endif
#ifdef DMK_USB_ENUMERATION_WAIT_MS
        // Enumeration control transfers must keep progressing even if an
        // event notification was coalesced with other task work.
        if (!tud_mounted())
            wait = pdMS_TO_TICKS(DMK_USB_ENUMERATION_WAIT_MS);
        else if (wait > pdMS_TO_TICKS(2))
            wait = pdMS_TO_TICKS(2);
#endif
#ifdef DMK_USB_ON_BATTERY
        // Check external VBUS while the USB controller is powered down.
        if (battery_usb_off)
            wait = pdMS_TO_TICKS(100);
#endif
        ulTaskNotifyTake(pdTRUE, wait);
    }
}

bool USB_HID_Init(void) {
    s_keyboard_queue = xQueueCreateStatic(KEYBOARD_REPORT_QUEUE_LENGTH, sizeof(queued_key_report_t),
                                          s_keyboard_queue_storage, &s_keyboard_queue_control);
    if (!s_keyboard_queue)
        return false;
    platform_usb_hw_init();
    platform_usb_stack_init();
    platform_usb_irq_init();
    s_usb_task_handle =
        xTaskCreateStatic(usb_device_task, "usbd", 512, NULL, TASK_PRIO_USBD, s_usb_task_stack, &s_usb_task_tcb);
    return (s_usb_task_handle != NULL);
}

void usb_notify_task(void) {
    if (s_usb_task_handle) {
        xTaskNotifyGive(s_usb_task_handle);
    }
}

static bool usb_hid_wait_ready(int timeout_ms) {
    if (!tud_mounted() || tud_suspended()) {
        return false;
    }
    while (timeout_ms > 0) {
        if (tud_hid_ready()) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
        timeout_ms--;
    }
    return tud_hid_ready();
}

static bool usb_hid_complete_send(bool sent) {
    if (sent && s_usb_task_handle) {
        xTaskNotifyGive(s_usb_task_handle);
    }
    return sent;
}

bool USB_HID_SendReport(const USB_HID_KeyboardReport_TypeDef *report) {
    if (!report || !s_keyboard_queue)
        return false;
#ifdef HHKB_HYBRID
    if (hhkb_hybrid_output_bluetooth()) {
        hhkb_hybrid_report(report->Modifier, report->Keycodes);
        return true;
    }
#endif
    taskENTER_CRITICAL();
    s_latest_keyboard_report = *report;
    taskEXIT_CRITICAL();
#ifdef DMK_ALTERNATE_HID_REPORT
    if (DMK_ALTERNATE_HID_REPORT(1, &report->Modifier, sizeof(*report) - 1U))
        return true;
#endif
    queued_key_report_t queued = {.report_id = 1, .keyboard = *report};
#ifdef DMK_USB_REPORT_TRACKING
    queued.tracking = hooks_dispatch_usb_keyboard_track();
#endif
    return usb_enqueue_key_report(&queued);
}

#ifdef HHKB_DEEP_REPEAT
void USB_HID_SendRepeat(const USB_HID_KeyboardReport_TypeDef *released,
                        const USB_HID_KeyboardReport_TypeDef *pressed) {
#ifdef HHKB_HYBRID
    if (!hhkb_hybrid_powered())
        return;
    if (hhkb_hybrid_output_bluetooth()) {
        hhkb_hybrid_repeat_report(pressed->Modifier, released->Keycodes, pressed->Keycodes);
        return;
    }
#endif
    if (!s_keyboard_queue || !tud_mounted() || tud_suspended())
        return;

    taskENTER_CRITICAL();
    // Keep room for real key transitions and enqueue both halves or neither.
    bool queued = !s_resync_pending && uxQueueSpacesAvailable(s_keyboard_queue) >= 4;
    if (queued) {
        queued_key_report_t report = {.report_id = 1, .keyboard = *released};
        xQueueSend(s_keyboard_queue, &report, 0);
        report.keyboard = *pressed;
        xQueueSend(s_keyboard_queue, &report, 0);
    }
    taskEXIT_CRITICAL();
    if (queued && s_usb_task_handle)
        xTaskNotifyGive(s_usb_task_handle);
}
#endif

bool USB_HID_SendConsumerReport(uint16_t usage) {
    if (!s_keyboard_queue)
        return false;
#ifdef HHKB_HYBRID
    if (hhkb_hybrid_output_bluetooth())
        return hhkb_hybrid_consumer_report(usage);
#endif
    taskENTER_CRITICAL();
    s_latest_consumer = usage;
    taskEXIT_CRITICAL();
#ifdef DMK_ALTERNATE_HID_REPORT
    const uint8_t payload[] = {(uint8_t)usage, (uint8_t)(usage >> 8)};
    if (DMK_ALTERNATE_HID_REPORT(2, payload, sizeof(payload)))
        return true;
#endif
    queued_key_report_t queued = {.report_id = 2, .consumer = usage};
    return usb_enqueue_key_report(&queued);
}

bool USB_HID_SendMouseReport(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan) {
#ifdef DMK_ALTERNATE_HID_REPORT
    const uint8_t payload[] = {buttons, (uint8_t)x, (uint8_t)y, (uint8_t)wheel, (uint8_t)pan};
    if (DMK_ALTERNATE_HID_REPORT(3, payload, sizeof(payload)))
        return true;
#endif
    if (!usb_hid_wait_ready(2)) {
        return false;
    }
    return usb_hid_complete_send(tud_hid_mouse_report(3, buttons, x, y, wheel, pan));
}

#ifndef NO_GAMEPAD
bool USB_HID_SendGamepadReport(int8_t x, int8_t y, int8_t z, int8_t rz, int8_t rx, int8_t ry, uint8_t hat,
                               uint32_t buttons) {
    if (!usb_hid_wait_ready(5)) {
        return false;
    }
    return usb_hid_complete_send(tud_hid_gamepad_report(4, x, y, z, rz, rx, ry, hat, buttons));
}
#endif
