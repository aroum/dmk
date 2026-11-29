#include "app_usb_hid.h"
#include "config.h"
#include "keyboard.h"
#include "led.h"
#include "rgb.h"
#include "usb.h"

#include "FreeRTOS.h"
#include "device/dcd.h"
#include "queue.h"
#include "task.h"
#include "task_internal.h"
#include "tusb.h"
#include "usb_report_diag.h"
#ifdef HHKB_HYBRID
#include "hybrid.h"
#include "stm32l072xx.h"
#endif

#if defined(MCU_rp2350)
#include "hardware/irq.h"
#elif defined(MCU_nrf52840)
#include "nrf.h"
#include "nrf_drv_clock.h"
#include "nrfx_power.h"

void USBD_IRQHandler(void) {
    tud_int_handler(0);
}

static void power_event_handler(nrfx_power_usb_evt_t event) {
    extern void tusb_hal_nrf_power_event(uint32_t event);
    tusb_hal_nrf_power_event((uint32_t)event);
}
#elif defined(MCU_milandr)
#include "MDR32FxQI_config.h"
#endif

static TaskHandle_t s_usb_task_handle = NULL;

#ifndef KEYBOARD_REPORT_QUEUE_LENGTH
#define KEYBOARD_REPORT_QUEUE_LENGTH 32
#endif
typedef struct {
    uint8_t report_id;
    USB_HID_KeyboardReport_TypeDef keyboard;
    uint16_t consumer;
} queued_key_report_t;
static StaticQueue_t s_keyboard_queue_control;
static uint8_t s_keyboard_queue_storage[KEYBOARD_REPORT_QUEUE_LENGTH * sizeof(queued_key_report_t)];
static QueueHandle_t s_keyboard_queue;
static USB_HID_KeyboardReport_TypeDef s_latest_keyboard_report = {.ReportID = 1};
static uint16_t s_latest_consumer;
#if defined(MATRIX_REPORT_BATCH) && defined(HHKB_SCAN_DIAGNOSTICS)
static volatile uint32_t s_usb_keyboard_queue_peak;
static volatile uint32_t s_usb_keyboard_queue_full;
#endif

#ifndef KEYBOARD_REPORT_ENQUEUE_TRIES
#define KEYBOARD_REPORT_ENQUEUE_TRIES 8
#endif
static volatile bool s_resync_pending;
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
    if (instance == 0 && len && (report[0] == 1 || report[0] == 2))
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
    if (sent)
        ++s_report_diag.submitted;
    else
        ++s_report_diag.busy;
#endif
    if (sent) {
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
#if defined(MATRIX_REPORT_BATCH) && defined(HHKB_SCAN_DIAGNOSTICS)
        if (uxQueueSpacesAvailable(s_keyboard_queue) == 0)
            s_usb_keyboard_queue_full++;
#endif
        if (xQueueSend(s_keyboard_queue, report, pdMS_TO_TICKS(1)) == pdTRUE) {
#if defined(MATRIX_REPORT_BATCH) && defined(HHKB_SCAN_DIAGNOSTICS)
            UBaseType_t waiting = uxQueueMessagesWaiting(s_keyboard_queue);
            if (waiting > s_usb_keyboard_queue_peak)
                s_usb_keyboard_queue_peak = waiting;
#endif
            if (s_usb_task_handle)
                xTaskNotifyGive(s_usb_task_handle);
            return true;
        }
    }
    if (tud_mounted() && !tud_suspended()) {
        // Host stopped polling: drop and resend the latest full state later.
#ifdef HHKB_USB_REPORT_DIAGNOSTICS
        ++s_report_diag.dropped;
#endif
        s_resync_pending = true;
        if (s_usb_task_handle)
            xTaskNotifyGive(s_usb_task_handle);
        return false;
    }
    return true;
}

#if (configSUPPORT_STATIC_ALLOCATION == 1)
static StaticTask_t s_usb_task_tcb;
static StackType_t s_usb_task_stack[512];
#endif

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
#if !defined(MCU_baikal)
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
#endif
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
#ifdef HHKB_HYBRID
    bool battery_usb_off = false;
#endif
    while (1) {
#ifdef HHKB_SCAN_DIAGNOSTICS
        TickType_t work_start = xTaskGetTickCount();
#endif
#ifdef HHKB_HYBRID
        // Only the USB owner task may tear down/recreate the TinyUSB stack.
        if (hhkb_hybrid_on_battery() && !battery_usb_off) {
            // VBUS detection is external on this board. Publish detach before
            // deinit so mounted/ready state and callbacks cannot remain stale.
            dcd_int_disable(0);
            dcd_event_bus_signal(0, DCD_EVENT_UNPLUGGED, false);
            tud_task_ext(0, false);
            tud_deinit(0);
            USB->CNTR = USB_CNTR_FRES | USB_CNTR_PDWN;
            RCC->APB1ENR &= ~(RCC_APB1ENR_USBEN | RCC_APB1ENR_CRSEN);
            RCC->CRRCR &= ~RCC_CRRCR_HSI48ON;
            RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
            SYSCFG->CFGR3 &=
                ~(SYSCFG_CFGR3_ENREF_HSI48 | SYSCFG_CFGR3_ENBUF_VREFINT_ADC | SYSCFG_CFGR3_ENBUF_SENSOR_ADC);
            battery_usb_off = true;
            led_resume();
            rgb_resume();
        } else if (!hhkb_hybrid_on_battery() && battery_usb_off) {
            // USB needs a fast APB clock. Let the matrix owner restore the
            // complete 32 MHz tree before initializing it from battery 4 MHz.
            if (SystemCoreClock != 32000000U) {
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1));
                continue;
            }
            SYSCFG->CFGR3 |= SYSCFG_CFGR3_ENREF_HSI48;
            RCC->CRRCR |= RCC_CRRCR_HSI48ON;
            while (!(RCC->CRRCR & RCC_CRRCR_HSI48RDY)) {
            }
            RCC->APB1ENR |= RCC_APB1ENR_USBEN | RCC_APB1ENR_CRSEN;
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
#if defined(MIDI_USB) && !defined(MCU_milandr)
        extern void tud_midi_rx_cb(uint8_t itf);
        while (tud_midi_available()) {
            tud_midi_rx_cb(0);
        }
#endif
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
            debug_console_flush();
#endif
        }
#ifdef HHKB_SCAN_DIAGNOSTICS
        TickType_t work_ticks = xTaskGetTickCount() - work_start;
        if (work_ticks >= pdMS_TO_TICKS(20)) {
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
#if defined(MCU_stm32l072)
        // Enumeration control transfers must keep progressing even if an
        // event notification was coalesced with other task work.
        if (!tud_mounted())
            wait = pdMS_TO_TICKS(1);
        else if (wait > pdMS_TO_TICKS(2))
            wait = pdMS_TO_TICKS(2);
#endif
#ifdef HHKB_HYBRID
        // After the l072 clamp: on battery the device stack is deinited, so
        // tud_mounted() is false and the clamp above would otherwise rewrite
        // this cadence to 1 ms and poll at 1 kHz until STOP entry.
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
#if defined(MCU_nrf52840)
    NVIC_SetPriority(USBD_IRQn, 5);

    ret_code_t clk_ret = nrf_drv_clock_init();
    if (clk_ret == NRF_SUCCESS || clk_ret == NRF_ERROR_MODULE_ALREADY_INITIALIZED) {
        nrf_drv_clock_lfclk_request(NULL);
    }

    const nrfx_power_config_t pwr_cfg = {0};
    nrfx_power_init(&pwr_cfg);

    const nrfx_power_usbevt_config_t usbevt_cfg = {.handler = power_event_handler};
    nrfx_power_usbevt_init(&usbevt_cfg);
    nrfx_power_usbevt_enable();

    extern void tusb_hal_nrf_power_event(uint32_t event);
    uint32_t usb_reg = NRF_POWER->USBREGSTATUS;
    if (usb_reg & POWER_USBREGSTATUS_VBUSDETECT_Msk) {
        tusb_hal_nrf_power_event(0); // USB_EVT_DETECTED
    }
    if (usb_reg & POWER_USBREGSTATUS_OUTPUTRDY_Msk) {
        tusb_hal_nrf_power_event(2); // USB_EVT_READY
    }
#endif

#if defined(MCU_baikal)
    tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
    tusb_init(0, &dev_init);
#else
    tusb_init();
#endif
#if defined(MCU_rp2350)
    irq_set_priority(USBCTRL_IRQ, 0x80);
#elif defined(MCU_milandr)
    NVIC_SetPriority(USB_IRQn, 6);
#endif
#if (configSUPPORT_STATIC_ALLOCATION == 1)
    s_usb_task_handle =
        xTaskCreateStatic(usb_device_task, "usbd", 512, NULL, TASK_PRIO_USBD, s_usb_task_stack, &s_usb_task_tcb);
#else
    xTaskCreate(usb_device_task, "usbd", 512, NULL, TASK_PRIO_USBD, &s_usb_task_handle);
#endif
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
    queued_key_report_t queued = {.report_id = 1, .keyboard = *report};
    return usb_enqueue_key_report(&queued);
}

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
    queued_key_report_t queued = {.report_id = 2, .consumer = usage};
    return usb_enqueue_key_report(&queued);
}

bool USB_HID_SendMouseReport(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan) {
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
