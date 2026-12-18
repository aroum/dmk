#include "studio_radio.h"

#include "layers.h"
#include "studio_behavior.h"
#include "studio_led.h"
#include "studio_power.h"

#include <string.h>

#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "hooks.h"
#include "keys.h"
#include "queue.h"
#include "task.h"
#include "task_internal.h"
#include "usb.h"

#define RADIO_COMMAND 4
#define SLOT_CYCLE 6
#define SLOT_PAIR_LAST 7
#define PROFILE_DISPLAY_MS 3000U
#define BATTERY_DISPLAY_MS 4000U
#define STUDIO_FLASH_PERIOD_MS 400U  // 200 ms on, 200 ms off.
#define STUDIO_BREATH_PERIOD_MS 750U // One breathing cycle (fade in + fade out).
#define PAIRING_DISPLAY_MS 30000U
// macOS delays Caps Lock activation (off->on) by 75 ms (kCapsLockDelayMS in
// IOHIDKeyboardFilter.mm) and discards faster taps; deactivation is instant.
// BLE uses local mirroring, so we emulate the same timing to keep the LED in
// sync with the host. USB needs no emulation: the authoritative LED report
// already arrives after the host applies its own delay.
#define CAPS_LOCK_DELAY_MS 75U
#define REPORT_QUEUE_LENGTH 32
#define UART_ERRORS (USART_ISR_PE | USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE)

typedef struct {
    uint32_t cycle;
    uint8_t value;
    uint8_t generation;
} radio_byte_t;

typedef struct {
    uint8_t type;
    uint8_t size;
    uint8_t payload[8];
} radio_report_t;

static radio_byte_t rx[256];
static volatile uint8_t rx_head, rx_tail;
static uint8_t rx_generation;
static QueueHandle_t reports, controls;
static TaskHandle_t radio_worker;
static bool route_to_radio, resync_pending;
static radio_report_t current[] = {
    {.type = 1, .size = 8},
    {.type = 2, .size = 5},
    {.type = 3, .size = 2},
};

static bool radio_present, battery_requested;
static volatile bool radio_connected;
static volatile bool radio_passcode;
static bool radio_advertising, pairing_requested;
static TickType_t last_connect_attempt;
static bool paired_slots_known, paired_slots_refresh;
static uint8_t paired_slots;
static volatile uint8_t active_slot = 0xff; // 0-3 = slot 1-4, 0xff = unknown.
enum { RADIO_AWAKE, RADIO_SLEEP_SETTLING, RADIO_ASLEEP };
static uint8_t radio_sleep_state;
static TickType_t radio_sleep_started;
static volatile uint8_t selected_slot = 0xff; // 0-3 = last selected slot, 0xff = none.

// Opt-in diagnostic build: only control/status metadata, never typed keys,
// passkey digits, host addresses or bond secrets. GET does not change state.
#ifdef STUDIO_RADIO_DIAGNOSTICS
typedef struct {
    uint32_t tick;
    uint8_t kind, a, b, c;
} radio_event_t;
static radio_event_t radio_events[64];
static uint32_t radio_event_total, radio_mask_tick;
static uint8_t radio_last_status = 0xff;
static void radio_trace(uint8_t kind, uint8_t a, uint8_t b, uint8_t c) {
    taskENTER_CRITICAL();
    radio_events[radio_event_total++ % 64U] = (radio_event_t){xTaskGetTickCount(), kind, a, b, c};
    taskEXIT_CRITICAL();
}
static void trace_u32(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(value >> (8U * i));
}
#else
#define radio_trace(...) ((void)0)
#endif

// LED display state (driven from the radio task).
static uint8_t display_slot;
static uint8_t display_color = STUDIO_LED_GREEN;
static TickType_t profile_display_until, battery_display_until, pairing_until;
static uint16_t battery_display_voltage;
static bool battery_display_requested;
static volatile bool caps_lock;
static volatile bool caps_lock_pending; // BLE: activation delay in progress.
static TickType_t caps_lock_pressed_at; // Tick the pending press began.

// Match Hybrid policy: battery always uses BT; USB power uses USB unless
// a profile action explicitly selects BT. Link loss must not select a USB host.
static volatile bool manual_bt_output;

bool studio_radio_usb_enabled(void) {
    return studio_vbus_present() && !manual_bt_output;
}

typedef struct {
    uint8_t slot;
    bool pair;
} profile_request_t;

static profile_request_t profile_request;

// Only the radio task changes profile/link/display state. The keyboard task
// queues actions (including passkey digits) instead of overwriting mailboxes.
static void request_profile(uint8_t slot, bool pair) {
    profile_request = (profile_request_t){.slot = slot, .pair = pair};
}

static uint8_t current_slot(void) {
    const uint8_t slot = selected_slot;
    return slot < 4 ? slot : studio_radio_last_slot();
}

#ifdef STUDIO_RADIO_DIAGNOSTICS
void studio_radio_diagnostics(const uint8_t *request, uint8_t *response) {
    const uint8_t page = request[3];
    const uint32_t seq = (uint32_t)request[4] | ((uint32_t)request[5] << 8) | ((uint32_t)request[6] << 16) |
                         ((uint32_t)request[7] << 24);
    memset(response + 3, 0, 29);
    response[3] = 1; // Protocol version
    response[4] = page;
    taskENTER_CRITICAL();
    if (!page) {
        response[5] = radio_present | (radio_connected << 1) | (radio_advertising << 2) | (radio_passcode << 3) |
                      (pairing_requested << 4) | (studio_radio_usb_enabled() << 5) | (paired_slots_known << 6) |
                      (paired_slots_refresh << 7);
        response[6] = paired_slots;
        response[7] = current_slot() + 1U;
        response[8] = profile_request.slot;
        response[9] = radio_last_status;
        trace_u32(response + 10, radio_event_total);
        trace_u32(response + 14, xTaskGetTickCount());
        trace_u32(response + 18, radio_mask_tick);
        response[22] = rx_generation;
        trace_u32(response + 23, configTICK_RATE_HZ);
        response[27] = 0xA0 | radio_sleep_state; // Tagged sleep-status extension.
        studio_power_diagnostics(response + 28);
    } else if (page == 1) {
        trace_u32(response + 6, seq);
        trace_u32(response + 18, radio_event_total);
        if (seq && seq <= radio_event_total) {
            if (radio_event_total - seq >= 64U)
                response[5] = 2; // overwritten
            else {
                response[5] = 1;
                const radio_event_t event = radio_events[(seq - 1U) % 64U];
                trace_u32(response + 10, event.tick);
                response[14] = event.kind;
                response[15] = event.a;
                response[16] = event.b;
                response[17] = event.c;
            }
        }
    }
    taskEXIT_CRITICAL();
}
#endif

static void cancel_radio_sleep(void);
static void apply_output_toggle(void);
static void route_reports(void);
static void send_passkey(uint8_t keycode);

// Per-profile status color: red, green, blue, yellow.
static uint8_t profile_color(uint8_t slot) {
    static const uint8_t colors[4] = {
        STUDIO_LED_RED,
        STUDIO_LED_GREEN,
        STUDIO_LED_BLUE,
        STUDIO_LED_YELLOW,
    };
    return colors[slot & 3];
}

// Remappable Bluetooth keys (VIA custom keycodes 0x7E02..0x7E10).
static void handle_control(uint16_t key) {
    if (key >= 0x7e02 && key < 0x7e11) {
        studio_power_activity();
        cancel_radio_sleep(); // Explicit controls always supersede sleep.
        radio_trace(1, (uint8_t)key, (uint8_t)(key >> 8), 0);
    }
    enum {
        SELECT_FIRST = 0x7E02,
        PAIR_FIRST = 0x7E06,
        SHOW_BATTERY = 0x7E0A,
        POWER = 0x7E0B, // Reserved: power off is not implemented.
        SLEEP = 0x7E0C, // Battery weak sleep (STUDIO_DEEP_SLEEP).
        PAIR_LAST = 0x7E0D,
        SHOW_PROFILE = 0x7E0E,
        CYCLE = 0x7E0F,
        TOGGLE_OUTPUT = 0x7E10,
        END = 0x7E11,
    };
    if (key < SELECT_FIRST || key >= END) {
        // Stock nRF 0x20110 consumes keycodes (digits/keypad digits and
        // Backspace/Delete); it submits the passkey after six digits.
        if (radio_passcode) {
            send_passkey((uint8_t)key);
        }
        return;
    }

    if (key < SHOW_BATTERY) {
        const bool pair = key >= PAIR_FIRST;
        const uint8_t slot = (uint8_t)(key - (pair ? PAIR_FIRST : SELECT_FIRST) + 1U);
        request_profile(slot, pair);
        return;
    }

    switch (key) {
    case SHOW_BATTERY:
        taskENTER_CRITICAL();
        battery_display_requested = true;
        battery_requested = true;
        taskEXIT_CRITICAL();
        xTaskNotifyGive(radio_worker);
        break;
    case PAIR_LAST:
        request_profile(SLOT_PAIR_LAST, true);
        break;
    case SHOW_PROFILE: {
        const TickType_t now = xTaskGetTickCount();
        taskENTER_CRITICAL();
        display_slot = current_slot();
        display_color = profile_color(display_slot);
        profile_display_until = now + pdMS_TO_TICKS(PROFILE_DISPLAY_MS);
        pairing_until = 0;
        taskEXIT_CRITICAL();
        xTaskNotifyGive(radio_worker);
        break;
    }
    case CYCLE:
        request_profile(SLOT_CYCLE, false);
        break;
    case TOGGLE_OUTPUT:
        apply_output_toggle();
        break;
    case SLEEP:
        studio_power_request_sleep();
        break;
    case POWER:
        // Full power-off remains unimplemented; weak sleep uses stop-link.
        break;
    }
}

bool studio_radio_profile_action(uint8_t slot, bool pair) {
    if (!controls || !radio_worker || slot < 1 || slot > 4)
        return false;
    const uint16_t action = (uint16_t)((pair ? 0x7E06 : 0x7E02) + slot - 1);
    if (xQueueSend(controls, &action, 0) != pdTRUE)
        return false;
    xTaskNotifyGive(radio_worker);
    return true;
}

uint8_t studio_radio_selected_profile(void) {
    return current_slot() + 1U;
}

uint8_t studio_radio_connected_profile(void) {
    const uint8_t slot = active_slot;
    return radio_connected && slot < 4 ? slot + 1U : 0;
}

static bool process_profile_key(uint32_t key, bool pressed) {
    if (key < 0x7E02 || key >= 0x7E11)
        return false;
    if (pressed) {
        const uint16_t action = (uint16_t)key;
        xQueueSend(controls, &action, 0);
        xTaskNotifyGive(radio_worker);
    }
    return true;
}

// Caps Lock LED: local mirror with the macOS timing emulated, since this is
// the only signal available over BLE (the stock nRF52 does not forward the
// host LED output report — it latches the byte at 0x20005FBC and never sends
// it; inbound type 0x05 is the raw/VIA report, not the LED). Activation is
// delayed CAPS_LOCK_DELAY_MS and a faster tap is discarded; deactivation is
// instant. USB instead follows the authoritative host LED report
// (hid_led_change hook), so no emulation is needed there.
static void on_key_sent(uint16_t keycode, bool pressed) {
    if (keycode == HID_KEY_CAPS_LOCK && !studio_radio_usb_enabled()) {
        if (pressed) {
            if (!caps_lock) {
                // Activation (off -> on): hold for CAPS_LOCK_DELAY_MS.
                caps_lock_pressed_at = xTaskGetTickCount();
                caps_lock_pending = true;
            } else {
                // Deactivation (on -> off) is instant.
                caps_lock = false;
                caps_lock_pending = false;
            }
        } else {
            // Releasing inside the activation window discards the press.
            caps_lock_pending = false;
        }
    }
    if (pressed && radio_passcode) {
        xQueueSend(controls, &keycode, 0);
        xTaskNotifyGive(radio_worker);
    }
}

DMK_HOOK_SUBSCRIBER(studio_radio_profile_hooks, .process_key = process_profile_key, .key_sent = on_key_sent);

// Host LED report (USB SET_REPORT): the authoritative Caps Lock state.
static void on_hid_led_change(uint8_t leds) {
    if (studio_radio_usb_enabled())
        caps_lock = (leds & 0x02) != 0;
}
DMK_HOOK_SUBSCRIBER(studio_radio_led_hooks, .hid_led_change = on_hid_led_change);

void USART2_IRQHandler(void) {
    const uint32_t status = USART2->ISR;
    if (status & UART_ERRORS) {
        ++rx_generation;
        USART2->ICR = USART_ICR_PECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_ORECF;
    }
    if (status & USART_ISR_RXNE) {
        const uint8_t value = (uint8_t)USART2->RDR;
        const uint8_t next = rx_head + 1U;
        if (next == rx_tail) {
            ++rx_generation;
        } else if (!(status & UART_ERRORS)) {
            rx[rx_head] = (radio_byte_t){DWT->CYCCNT, value, rx_generation};
            rx_head = next;
        }
    }
    if (status & USART_ISR_IDLE) {
        USART2->ICR = USART_ICR_IDLECF;
        BaseType_t wake = pdFALSE;
        vTaskNotifyGiveFromISR(radio_worker, &wake);
        portYIELD_FROM_ISR(wake);
    }
}

static void uart_write(uint8_t value) {
    while (!(USART2->ISR & USART_ISR_TXE)) {
    }
    USART2->TDR = value;
}

static void write_report(const radio_report_t *report) {
    if (report->type == RADIO_COMMAND && report->size >= 2 &&
        (report->payload[0] == 1 || (report->payload[0] == 6 && report->payload[1] == 5)))
        radio_trace(2, report->payload[0], report->payload[1], report->size >= 3 ? report->payload[2] : 0);
    uart_write(0xFD);
    uart_write(report->size + 1U);
    uart_write(report->type);
    for (unsigned i = 0; i < report->size; ++i)
        uart_write(report->payload[i]);
}

static void send_passkey(uint8_t keycode) {
    const radio_report_t report = {.type = RADIO_COMMAND, .size = 2, .payload = {5, keycode}};
    write_report(&report);
}

// Send an all-released copy of every HID report to the old BLE host before a
// switch; relative motion is never replayed.
static void release_current_output(void) {
    if (!radio_connected)
        return;
    for (unsigned i = 0; i < sizeof(current) / sizeof(current[0]); ++i) {
        const radio_report_t release = {.type = current[i].type, .size = current[i].size};
        write_report(&release);
    }
}

static void stop_radio(void) {
    release_current_output();
    // Stock nRF dispatch: cmd 1/sub 6 -> event 11 -> 0x1fe14(0).
    // This stops advertising/disconnects without deleting bonds (sub 4 does).
    const radio_report_t disconnect = {.type = RADIO_COMMAND, .size = 2, .payload = {1, 6}};
    write_report(&disconnect);
    taskENTER_CRITICAL();
    radio_connected = radio_passcode = radio_advertising = false;
    active_slot = 0xff;
    xQueueReset(reports);
    resync_pending = true;
    taskEXIT_CRITICAL();
}

// All UART writes and profile changes stay in the radio task. Never issue the
// disconnect handshake from the idle hook with interrupts/scheduler masked.
static void cancel_radio_sleep(void) {
    if (radio_sleep_state == RADIO_AWAKE)
        return;
    studio_power_radio_asleep(false);
    radio_sleep_state = RADIO_AWAKE;
    studio_power_activity();
    // Keep current selection (including an empty slot); only ordinary Select
    // may reconnect it, never Pair. Later queued explicit controls take priority.
    if (!studio_radio_usb_enabled() && !profile_request.slot && !pairing_requested && !radio_connected &&
        !radio_advertising)
        request_profile((uint8_t)(current_slot() + 1U), false);
    radio_trace(6, RADIO_AWAKE, current_slot(), 0);
}

static bool service_radio_sleep(TickType_t now) {
    if (!studio_power_sleep_requested()) {
        cancel_radio_sleep();
        return false;
    }
    if (radio_sleep_state == RADIO_AWAKE) {
        // Finish discovery/control/pairing first. A held key is rejected by the
        // power policy, so released reports can safely precede disconnection.
        if (!radio_present || !paired_slots_known || profile_request.slot || pairing_requested || radio_passcode)
            return false;
        stop_radio(); // Existing stock cmd 1/sub 6: no bond erasure.
        profile_display_until = battery_display_until = pairing_until = 0;
        radio_sleep_started = now;
        radio_sleep_state = RADIO_SLEEP_SETTLING;
        studio_power_radio_asleep(false);
        radio_trace(6, RADIO_SLEEP_SETTLING, current_slot(), 0);
    }
    if (radio_sleep_state == RADIO_SLEEP_SETTLING && now - radio_sleep_started >= pdMS_TO_TICKS(350)) {
        // Same settling interval as Studio profile switching, with the UART
        // receiver and scheduler live throughout. Do not trust our locally
        // cleared connected flag as an acknowledgement from the Nordic.
        if (radio_connected || radio_advertising) {
            cancel_radio_sleep();
            return false;
        }
        radio_sleep_state = RADIO_ASLEEP;
        studio_power_radio_asleep(true);
        radio_trace(6, RADIO_ASLEEP, current_slot(), 0);
    } else if (radio_sleep_state == RADIO_ASLEEP && radio_connected) {
        // A genuine incoming link event may wake the radio, like Hybrid.
        cancel_radio_sleep();
        return false;
    }
    // Suppress auto-reconnect, profile refresh and battery traffic while idle.
    // Other IRQs may briefly resume the CPU without cancelling logical sleep.
    studio_led_set(0, 0);
    return true;
}

static void address_query(void) {
    const radio_report_t query = {.type = RADIO_COMMAND, .size = 2, .payload = {4, 0}};
    write_report(&query);
}

static void query_paired_slots(void) {
    const radio_report_t query = {.type = RADIO_COMMAND, .size = 2, .payload = {6, 5}};
    write_report(&query);
}

static void send_battery(uint16_t centivolts) {
    const radio_report_t report = {
        .type = RADIO_COMMAND,
        .size = 4,
        .payload = {6, 6, (uint8_t)(centivolts >> 8), (uint8_t)centivolts},
    };
    write_report(&report);
}

static void process_reply(const studio_radio_parser_t *parser) {
    const uint8_t *body = parser->body;
    // Diagnostic: record every inbound nRF->STM32 frame (type, length, first
    // payload byte) so the radio traffic is observable while toggling Caps
    // Lock over BLE. Inbound frames never carry typed keys: type 0x04 is
    // link/pairing control, type 0x05 is the 32-byte raw/VIA report.
    radio_trace(8, body[0], parser->used, parser->used > 1 ? body[1] : 0);
    if (parser->used == 8 && body[0] == RADIO_COMMAND && body[1] == 4) {
        if (!radio_present)
            battery_requested = true;
        radio_present = true;
        radio_trace(5, 1, 0, 0);
    }
    if (parser->used == 3 && body[0] == RADIO_COMMAND && body[1] == 5 && body[2] <= 1) {
        taskENTER_CRITICAL();
        radio_passcode = body[2] != 0;
        radio_trace(4, body[2], 0, 0);
        resync_pending = true;
        taskEXIT_CRITICAL();
    }
    if (parser->used != 4 || body[0] != RADIO_COMMAND || body[1] != 6)
        return;
    radio_trace(3, body[2], body[2] == 5 ? body[3] : 0, 0);
#ifdef STUDIO_RADIO_DIAGNOSTICS
    radio_last_status = body[2];
    if (body[2] == 5)
        radio_mask_tick = xTaskGetTickCount();
#endif
    switch (body[2]) {
    case 0: // Fast advertising
    case 1: // Slow advertising
    case 4: // Disconnected
        radio_advertising = body[2] != 4;
        taskENTER_CRITICAL();
        radio_connected = false;
        radio_passcode = false;
        active_slot = 0xff;
        resync_pending = true;
        taskEXIT_CRITICAL();
        break;
    case 2:
    case 3:
        if (!radio_connected) {
            paired_slots_refresh = true;
            // Confirm the (re)connection with a profile-color LED flash.
            if (selected_slot < 4) {
                display_slot = selected_slot;
                display_color = profile_color(display_slot);
                profile_display_until = xTaskGetTickCount() + pdMS_TO_TICKS(PROFILE_DISPLAY_MS);
            }
        }
        taskENTER_CRITICAL();
        radio_connected = true;
        radio_passcode = false;
        resync_pending = true;
        taskEXIT_CRITICAL();
        radio_advertising = pairing_requested = false;
        active_slot = selected_slot;
        pairing_until = 0;
        break;
    case 5:
        paired_slots = body[3] & 0x0F;
        paired_slots_known = true;
        paired_slots_refresh = false;
        break;
    case 6:
        battery_requested = true;
        break;
    }
}

static void drain_rx(void) {
    static studio_radio_parser_t parser;
    static radio_byte_t previous;
    for (unsigned i = 0; i < sizeof(rx) / sizeof(rx[0]); ++i) {
        taskENTER_CRITICAL();
        if (rx_tail == rx_head) {
            taskEXIT_CRITICAL();
            return;
        }
        const radio_byte_t sample = rx[rx_tail++];
        taskEXIT_CRITICAL();

        if (sample.generation != previous.generation || sample.cycle - previous.cycle > configCPU_CLOCK_HZ / 200U)
            parser = (studio_radio_parser_t){0};
        previous = sample;
        if (studio_radio_parse(&parser, sample.value))
            process_reply(&parser);
    }
}

#ifdef STUDIO_LANGUAGE_MODEL
uint8_t studio_radio_typing_target(unsigned report_count) {
    if (!radio_connected || active_slot >= 4 || active_slot != selected_slot || radio_passcode || !route_to_radio ||
        resync_pending || !reports || uxQueueSpacesAvailable(reports) < report_count)
        return 0;
    return active_slot + 2U;
}
#endif

bool studio_radio_hid(uint8_t report_id, const uint8_t *payload, uint8_t size) {
    // DMK HID order: keyboard, consumer, mouse. The radio swaps the last two.
    static const uint8_t radio_type[] = {1, 3, 2};
    if (!report_id || report_id > sizeof(radio_type))
        return false;
    const uint8_t type = radio_type[report_id - 1];
    if (size != current[type - 1].size)
        return false;

    radio_report_t *state = &current[type - 1];
    radio_report_t outgoing = {.type = type, .size = size};
    memcpy(outgoing.payload, payload, size);
    taskENTER_CRITICAL();
    if (type == 2)
        state->payload[0] = payload[0]; // Relative motion is never replayed.
    else
        memcpy(state->payload, payload, size);

    const bool routed = !studio_radio_usb_enabled();
    if (routed && radio_connected && !radio_passcode && xQueueSend(reports, &outgoing, 0) != pdTRUE)
        resync_pending = true;
    taskEXIT_CRITICAL();
    if (routed)
        xTaskNotifyGive(radio_worker);
    return routed;
}

static void route_reports(void) {
    const bool preferred = !studio_radio_usb_enabled();
    radio_report_t snapshot[3];
    taskENTER_CRITICAL();
    const bool changed = preferred != route_to_radio;
    const bool synchronize = changed || resync_pending;
    route_to_radio = preferred;
    if (synchronize) {
        xQueueReset(reports);
        memcpy(snapshot, current, sizeof(snapshot));
        resync_pending = false;
    }
    taskEXIT_CRITICAL();
    if (synchronize && radio_connected && !radio_passcode) {
        for (unsigned i = 0; i < sizeof(snapshot) / sizeof(snapshot[0]); ++i) {
            if (!preferred)
                memset(snapshot[i].payload, 0, sizeof(snapshot[i].payload));
            write_report(&snapshot[i]);
        }
    }
    radio_report_t report;
    for (unsigned i = 0;
         preferred && radio_connected && !radio_passcode && i < 4 && xQueueReceive(reports, &report, 0) == pdTRUE; ++i)
        write_report(&report);
}

static void handle_profile_request(TickType_t now) {
    if (!profile_request.slot || !radio_present || !paired_slots_known)
        return;
    profile_request_t request = profile_request;
    profile_request.slot = 0;
    if (request.slot == SLOT_CYCLE)
        request.slot = (uint8_t)(((current_slot() + 1U) & 3) + 1U);
    else if (request.slot == SLOT_PAIR_LAST)
        request.slot = (uint8_t)(current_slot() + 1U);
    if (request.slot < 1 || request.slot > 4)
        return;
    // Selecting a profile is user intent, independent of whether it has a
    // bond. Match Hybrid: remember/display empty profiles and cancel pairing.

    if (studio_vbus_present())
        manual_bt_output = true;
    selected_slot = (uint8_t)(request.slot - 1U);
    studio_radio_save_slot(selected_slot);
    display_slot = selected_slot;
    display_color = profile_color(display_slot);
    // Match Hybrid: release the old host, then let the nRF select/pair command
    // disconnect the old link and start the new connect/advertise itself.
    // Sending stop [1,6] first leaves the radio in a stopped-advertising state
    // where the following select/pair can no longer connect (observed when
    // switching away from an already-connected profile). Only an empty
    // selection stops the link explicitly.
    release_current_output();
    taskENTER_CRITICAL();
    radio_connected = radio_passcode = false;
    active_slot = 0xff;
    xQueueReset(reports);
    resync_pending = true;
    taskEXIT_CRITICAL();
    route_reports();
    // Stock nRF select (0x1f654) returns 0xff for an empty profile. Do not
    // forward that invalid bond index into its connect path. Selection still
    // takes effect locally; only an explicit Pair action starts pairing.
    const bool bonded = (paired_slots & (1U << selected_slot)) != 0;
    const bool start_radio = request.pair || bonded;
    if (start_radio) {
        const radio_report_t command = {
            .type = RADIO_COMMAND,
            .size = 3,
            .payload = {1, request.pair ? 2 : 0, request.slot}, // Wire slots are 1-based.
        };
        write_report(&command);
    } else {
        // Empty profile: stop the link/advertising and stay disconnected.
        const radio_report_t stop = {.type = RADIO_COMMAND, .size = 2, .payload = {1, 6}};
        write_report(&stop);
    }
    now = xTaskGetTickCount();
    pairing_requested = request.pair;
    pairing_until = request.pair ? now + pdMS_TO_TICKS(PAIRING_DISPLAY_MS) : 0;
    profile_display_until = request.pair ? 0 : now + pdMS_TO_TICKS(PROFILE_DISPLAY_MS);
    last_connect_attempt = now;
    radio_advertising = start_radio;
    // Refresh asynchronously without revoking known bonds. During pairing the
    // reply can be delayed; Select must still cancel it and reconnect a known
    // profile (e.g. Pair 2 -> Select 1), rather than waiting on that reply.
    paired_slots_refresh = true;
}

static void apply_output_toggle(void) {
    const TickType_t now = xTaskGetTickCount();
    // Like Hybrid, toggling on battery cannot select an unavailable USB host.
    // It selects USB for the next cable connection, while BT stays usable now.
    if (!studio_vbus_present()) {
        manual_bt_output = false;
        return;
    }
    if (!studio_radio_usb_enabled()) {
        profile_request.slot = 0; // Cancel a not-yet-resolved BLE request.
        pairing_requested = false;
        manual_bt_output = false;
        if (radio_present)
            stop_radio();
        display_slot = 0;
        display_color = STUDIO_LED_WHITE;
    } else {
        manual_bt_output = true;
        display_slot = current_slot();
        display_color = profile_color(display_slot);
        request_profile((uint8_t)(current_slot() + 1U), false);
    }
    profile_display_until = now + pdMS_TO_TICKS(PROFILE_DISPLAY_MS);
    pairing_until = 0;
    route_reports();
}

static void reconnect_if_needed(TickType_t now) {
    if (radio_sleep_state != RADIO_AWAKE || studio_radio_usb_enabled() || !radio_present || !paired_slots_known ||
        radio_connected || radio_passcode || profile_request.slot)
        return;
    if (pairing_requested) {
        if ((int32_t)(pairing_until - now) > 0)
            return;
        pairing_requested = false;
    }
    // Leave active advertising alone. Retry if no status/connection arrived
    // for a minute, or after a disconnect, without ever entering pairing mode.
    const TickType_t retry = pdMS_TO_TICKS(radio_advertising ? 60000 : 5000);
    if (now - last_connect_attempt >= retry && (paired_slots & (1U << current_slot())))
        request_profile((uint8_t)(current_slot() + 1U), false);
}

// Number of flashes for a battery voltage, matching the hhkb_pro hybrid's
// 1..4 blink count (low..full). USB/external power reads 600 (full).
static uint8_t battery_flashes(uint16_t centivolts) {
    if (centivolts >= 390)
        return 4;
    if (centivolts >= 360)
        return 3;
    if (centivolts >= 340)
        return 2;
    return 1;
}

// 0..255 triangle wave over `period` ticks: fade in then fade out.
static uint8_t breath_brightness(TickType_t elapsed, TickType_t period) {
    const TickType_t phase = elapsed % period;
    const TickType_t half = period / 2U;
    if (phase < half)
        return (uint8_t)((phase * 255U) / half);
    return (uint8_t)(((period - phase) * 255U) / half);
}

static uint32_t led_rgb(uint8_t red, uint8_t green, uint8_t blue) {
    return ((uint32_t)red << 16) | ((uint32_t)green << 8) | blue;
}

static uint32_t led_hs_color(uint8_t hue, uint8_t saturation, uint8_t brightness) {
    const unsigned wheel = hue * 6U;
    const unsigned fraction = wheel % 256U;
    const uint8_t chroma = (brightness * saturation + 127U) / 255U;
    const uint8_t low = brightness - chroma;
    const uint8_t rising = low + (chroma * fraction) / 256U;
    const uint8_t falling = brightness - (chroma * fraction) / 256U;

    switch (wheel / 256U) {
    case 0:
        return led_rgb(brightness, rising, low);
    case 1:
        return led_rgb(falling, brightness, low);
    case 2:
        return led_rgb(low, brightness, rising);
    case 3:
        return led_rgb(low, falling, brightness);
    case 4:
        return led_rgb(rising, low, brightness);
    default:
        return led_rgb(brightness, low, falling);
    }
}

enum {
    AUTO_LED_ALT_BASE = 11,
    AUTO_LED_BLE,
    STATUS_LED_PAIRING,
    STATUS_LED_PASSCODE,
    STATUS_LED_PROFILE,
    STATUS_LED_BATTERY,
};

static uint8_t automatic_led_event(TickType_t now) {
    if (radio_passcode)
        return STATUS_LED_PASSCODE;
    if ((int32_t)(pairing_until - now) > 0)
        return STATUS_LED_PAIRING;
    if ((int32_t)(profile_display_until - now) > 0)
        return STATUS_LED_PROFILE;
    if ((int32_t)(battery_display_until - now) > 0)
        return STATUS_LED_BATTERY;
    switch (studio_indicator_mode()) {
    case STUDIO_LED_MODE_CAPS:
        return STUDIO_LED_EVENT_CAPS;
    case STUDIO_LED_MODE_LAYER:
        return STUDIO_LED_EVENT_LAYER;
    case STUDIO_LED_MODE_ALT_BASE:
        return AUTO_LED_ALT_BASE;
    case STUDIO_LED_MODE_BLE:
        return AUTO_LED_BLE;
    default:
        return STUDIO_LED_EVENT_OFF;
    }
}

static uint8_t led_event_signal(uint8_t event, TickType_t now, uint8_t *color) {
    *color = STUDIO_LED_GREEN;
    switch (event) {
    case STATUS_LED_PASSCODE:
        *color = display_color;
        return radio_passcode && now % pdMS_TO_TICKS(250) < pdMS_TO_TICKS(125) ? 255 : 0;
    case STATUS_LED_PAIRING:
        *color = display_color;
        return !radio_passcode && (int32_t)(pairing_until - now) > 0 && now % pdMS_TO_TICKS(500) < pdMS_TO_TICKS(250)
                   ? 255
                   : 0;
    case STATUS_LED_PROFILE:
    case STATUS_LED_BATTERY: {
        const bool profile = event == STATUS_LED_PROFILE;
        const TickType_t until = profile ? profile_display_until : battery_display_until;
        if ((int32_t)(until - now) <= 0)
            return 0;
        const TickType_t duration = pdMS_TO_TICKS(profile ? PROFILE_DISPLAY_MS : BATTERY_DISPLAY_MS);
        const TickType_t elapsed = duration - (until - now);
        const TickType_t breaths = profile ? display_slot + 1U : battery_flashes(battery_display_voltage);
        const TickType_t period = pdMS_TO_TICKS(STUDIO_BREATH_PERIOD_MS);
        if (profile)
            *color = display_color;
        return elapsed < breaths * period ? breath_brightness(elapsed, period) : 0;
    }
    case STUDIO_LED_EVENT_CAPS:
        *color = STUDIO_LED_YELLOW;
        return caps_lock ? 255 : 0;
    case STUDIO_LED_EVENT_LAYER: {
        const uint16_t base = layers_get_default();
        return (layers_get_state() & ~(base ? base : 1U)) ? 255 : 0;
    }
    case STUDIO_LED_EVENT_DEFAULT_2:
        return (layers_get_default() & (1U << 2)) ? 255 : 0;
    case STUDIO_LED_EVENT_HEARTBEAT:
        return ((now / pdMS_TO_TICKS(500)) & 1U) ? 255 : 0;
    case AUTO_LED_ALT_BASE:
        *color = STUDIO_LED_BLUE;
        return (layers_get_default() & ~1U) ? 255 : 0;
    case AUTO_LED_BLE:
        *color = profile_color(current_slot());
        return studio_radio_usb_enabled() ? 0 : 255;
    default:
        return 0;
    }
}

static void drive_led_display(TickType_t now) {
    uint32_t colors[STUDIO_LED_COUNT];
    const uint8_t automatic_event = automatic_led_event(now);
    uint8_t automatic_color;
    const uint8_t automatic_brightness = led_event_signal(automatic_event, now, &automatic_color);
    uint32_t automatic_rgb = led_rgb((automatic_color & STUDIO_LED_RED) ? automatic_brightness : 0,
                                     (automatic_color & STUDIO_LED_GREEN) ? automatic_brightness : 0,
                                     (automatic_color & STUDIO_LED_BLUE) ? automatic_brightness : 0);
    if (automatic_event >= STATUS_LED_PAIRING) {
        // Radio and battery indications keep ownership of all four LEDs.
        studio_led_set_brightness(automatic_brightness ? 0x0F : 0, automatic_color, automatic_brightness);
        return;
    }

    uint8_t hue, saturation;
    if (automatic_event != STUDIO_LED_EVENT_OFF && studio_indicator_color(&hue, &saturation))
        automatic_rgb = led_hs_color(hue, saturation, automatic_brightness);

    for (unsigned led = 0; led < STUDIO_LED_COUNT; ++led) {
        const uint8_t event = studio_indicator_event(led, &hue, &saturation);
        if (event == STUDIO_LED_EVENT_AUTO) {
            colors[led] = automatic_rgb;
        } else {
            uint8_t unused_color;
            const uint8_t brightness = led_event_signal(event, now, &unused_color);
            colors[led] = led_hs_color(hue, saturation, brightness);
        }
    }
    studio_led_set_frame(colors);
}

static void service_controls(void) {
    uint16_t action;
    for (unsigned i = 0; i < 8 && xQueueReceive(controls, &action, 0) == pdTRUE; ++i) {
        handle_control(action);
        handle_profile_request(xTaskGetTickCount());
    }
}

static void power_source_changed(bool vbus) {
    // Cable transitions are activity: do not inherit an expired USB idle timer
    // or a partly completed radio-sleep handoff when entering battery mode.
    studio_power_activity();
    cancel_radio_sleep();
    // Unplugging an already selected BLE output must not restart its profile:
    // profile selection sends stop_radio() and would tear down the live link.
    // Keep advertising/passcode/pairing and explicit queued choices intact too.
    if (!vbus && !profile_request.slot && !pairing_requested && !radio_connected && !radio_advertising &&
        !radio_passcode)
        request_profile((uint8_t)(current_slot() + 1U), false);
    else if (vbus && !manual_bt_output) {
        profile_request.slot = 0;
        pairing_requested = false;
        pairing_until = 0;
        if (radio_present)
            stop_radio();
        // Single white breath on USB connect, then off (stock behavior).
        display_slot = 0;
        display_color = STUDIO_LED_WHITE;
        profile_display_until = xTaskGetTickCount() + pdMS_TO_TICKS(PROFILE_DISPLAY_MS);
    }
    battery_requested = true;
}

// Complete a pending BLE Caps Lock activation once the macOS-equivalent delay
// has elapsed. Kept separate from radio_task so the routing tests can drive it.
static void service_caps_lock_delay(TickType_t now) {
    if (!studio_radio_usb_enabled() && caps_lock_pending &&
        now - caps_lock_pressed_at >= pdMS_TO_TICKS(CAPS_LOCK_DELAY_MS)) {
        caps_lock = true;
        caps_lock_pending = false;
    }
}

static void radio_task(void *argument) {
    (void)argument;
    TickType_t last_query = xTaskGetTickCount();
    TickType_t last_slots_query = last_query;
    TickType_t last_measurement = last_query;
    uint16_t sent_battery = 0;
    bool previous_vbus = studio_vbus_present();
    for (;;) {
        drain_rx();
        service_controls();
        drain_rx();
        const bool vbus = studio_vbus_present();
        if (vbus != previous_vbus) {
            power_source_changed(vbus);
            previous_vbus = vbus;
        }
        const TickType_t now = xTaskGetTickCount();
        if (service_radio_sleep(now)) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
            continue;
        }
        route_reports();
        if (!radio_present && now - last_query >= pdMS_TO_TICKS(1000)) {
            address_query();
            last_query = now;
        }

        // Diagnostic builds poll the mask even after a cache refresh completes,
        // so a later radio-side bond change remains visible in the capture.
#ifdef STUDIO_RADIO_DIAGNOSTICS
        const bool poll_slots = true;
#else
        const bool poll_slots = !paired_slots_known || paired_slots_refresh;
#endif
        if (radio_present && poll_slots && now - last_slots_query >= pdMS_TO_TICKS(1000)) {
            query_paired_slots();
            last_slots_query = now;
        }
        reconnect_if_needed(now);
        handle_profile_request(now);

        if (radio_present && (battery_requested || now - last_measurement >= pdMS_TO_TICKS(5000))) {
            uint16_t voltage = studio_battery_measure();
            // The first ADC reading after a cold start can fail; retry a few
            // times so a user-requested battery display isn't dropped.
            if (!voltage && battery_display_requested) {
                for (unsigned i = 0; i < 3 && !voltage; ++i)
                    voltage = studio_battery_measure();
            }
            if (voltage && (battery_requested || voltage != sent_battery)) {
                send_battery(voltage);
                sent_battery = voltage;
                battery_requested = false;
            }
            // Rate-limit retries when ADC readings fail.
            if (!voltage)
                battery_requested = false;
            if (battery_display_requested && voltage) {
                battery_display_voltage = voltage;
                battery_display_until = now + pdMS_TO_TICKS(BATTERY_DISPLAY_MS);
                battery_display_requested = false;
            }
            previous_vbus = vbus;
            last_measurement = now;
        }
        service_caps_lock_delay(now);
        drive_led_display(xTaskGetTickCount());
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
    }
}

void studio_radio_start(void) {
    static StaticQueue_t queue, control_queue;
    static uint8_t control_storage[32 * sizeof(uint16_t)];
    static uint8_t storage[REPORT_QUEUE_LENGTH * sizeof(radio_report_t)];
    static StaticTask_t task;
    static StackType_t stack[272];

    selected_slot = studio_radio_last_slot();
    if (studio_vbus_present()) {
        // Single white breath when the board boots on USB power, like stock.
        display_slot = 0;
        display_color = STUDIO_LED_WHITE;
        profile_display_until = xTaskGetTickCount() + pdMS_TO_TICKS(PROFILE_DISPLAY_MS);
    }
    studio_battery_init();
    controls = xQueueCreateStatic(32, sizeof(uint16_t), control_storage, &control_queue);
    reports = xQueueCreateStatic(REPORT_QUEUE_LENGTH, sizeof(radio_report_t), storage, &queue);
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;
    (void)RCC->APB1ENR1;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_USART2RST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_USART2RST;
    RCC->CCIPR &= ~RCC_CCIPR_USART2SEL; // PCLK1 follows HCLK.
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFFUL << 8)) | (0x77UL << 8);
    GPIOA->OTYPER &= ~((1UL << 2) | (1UL << 3));
    GPIOA->PUPDR = (GPIOA->PUPDR & ~(0xFUL << 4)) | (1UL << 6);
    GPIOA->MODER = (GPIOA->MODER & ~(0xFUL << 4)) | (0xAUL << 4);
    USART2->BRR = STUDIO_RADIO_BRR;
    USART2->CR3 = USART_CR3_EIE;
    radio_worker = xTaskCreateStatic(radio_task, "studio-radio", sizeof(stack) / sizeof(stack[0]), NULL, TASK_PRIO_DEF,
                                     stack, &task);
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_IDLEIE | USART_CR1_UE;
    NVIC_SetPriority(USART2_IRQn, 6);
    NVIC_EnableIRQ(USART2_IRQn);
}
