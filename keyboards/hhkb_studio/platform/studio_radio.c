#include "studio_radio.h"

#include <string.h>

#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "keys.h"
#include "layers.h"
#include "queue.h"
#include "task.h"
#include "task_internal.h"
#include "usb.h"

#define RADIO_COMMAND 4
#define SLOT_AUTO_PAIR 5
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

extern volatile bool usb_mounted;

static radio_byte_t rx[256];
static volatile uint8_t rx_head, rx_tail;
static uint8_t rx_generation;
static QueueHandle_t reports;
static TaskHandle_t radio_worker;
static bool route_to_radio, resync_pending;
static radio_report_t current[] = {
    {.type = 1, .size = 8}, {.type = 2, .size = 5}, {.type = 3, .size = 2},
};

static bool radio_present, radio_connected, radio_passcode, battery_requested;
static bool paired_slots_known;
static uint8_t paired_slots;

typedef struct {
    TickType_t created;
    uint8_t slot;
    bool pair;
} profile_request_t;

static profile_request_t profile_request;

bool hook_matrix_change(uint8_t row, uint8_t col, bool pressed) {
    static bool pairing_armed, consumed_q;
    static TickType_t armed_at;
    static uint16_t consumed_numbers;

    if (!pressed) {
        if (row == 0 && (consumed_numbers & (1U << col))) {
            consumed_numbers &= ~(1U << col);
            return true;
        }
        if (row == 1 && col == 1 && consumed_q) {
            consumed_q = false;
            return true;
        }
        return false;
    }
    if (layers_get_active() != 1)
        return false;

    const TickType_t now = xTaskGetTickCount();
    if (row == 1 && col == 1) { // Fn + Q arms pairing.
        pairing_armed = true;
        consumed_q = true;
        armed_at = now;
        taskENTER_CRITICAL();
        profile_request = (profile_request_t){.created = now, .slot = SLOT_AUTO_PAIR, .pair = true};
        taskEXIT_CRITICAL();
        xTaskNotifyGive(radio_worker);
        return true;
    }
    if (row != 0 || col < 1 || col > 4 ||
        !(usb_get_effective_modifiers() & (MOD_LCTRL | MOD_RCTRL)))
        return false;

    const bool pair = pairing_armed && now - armed_at < pdMS_TO_TICKS(30000);
    pairing_armed = false;
    consumed_numbers |= 1U << col;
    taskENTER_CRITICAL();
    profile_request = (profile_request_t){.created = now, .slot = col, .pair = pair};
    taskEXIT_CRITICAL();
    xTaskNotifyGive(radio_worker);
    return true;
}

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
    uart_write(0xFD);
    uart_write(report->size + 1U);
    uart_write(report->type);
    for (unsigned i = 0; i < report->size; ++i)
        uart_write(report->payload[i]);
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
        .type = RADIO_COMMAND, .size = 4,
        .payload = {6, 6, (uint8_t)(centivolts >> 8), (uint8_t)centivolts},
    };
    write_report(&report);
}

static void process_reply(const studio_radio_parser_t *parser) {
    const uint8_t *body = parser->body;
    if (parser->used == 8 && body[0] == RADIO_COMMAND && body[1] == 4) {
        if (!radio_present)
            battery_requested = true;
        radio_present = true;
    }
    if (parser->used == 3 && body[0] == RADIO_COMMAND && body[1] == 5 && body[2] <= 1)
        radio_passcode = body[2] != 0;
    if (parser->used != 4 || body[0] != RADIO_COMMAND || body[1] != 6)
        return;
    switch (body[2]) {
    case 0: // Fast advertising
    case 1: // Slow advertising
    case 4: // Disconnected
        radio_connected = false;
        radio_passcode = false;
        break;
    case 2:
    case 3:
        if (!radio_connected)
            paired_slots_known = false;
        radio_connected = true;
        radio_passcode = false;
        break;
    case 5:
        paired_slots = body[3] & 0x0F;
        paired_slots_known = true;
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

        if (sample.generation != previous.generation ||
            sample.cycle - previous.cycle > configCPU_CLOCK_HZ / 200U)
            parser = (studio_radio_parser_t){0};
        previous = sample;
        if (studio_radio_parse(&parser, sample.value))
            process_reply(&parser);
    }
}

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

    const bool routed = route_to_radio;
    if (routed && xQueueSend(reports, &outgoing, 0) != pdTRUE)
        resync_pending = true;
    taskEXIT_CRITICAL();
    if (routed)
        xTaskNotifyGive(radio_worker);
    return routed;
}

static void route_reports(void) {
    const bool preferred = radio_present &&
                           (radio_passcode || (radio_connected && !(studio_vbus_present() && usb_mounted)));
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
    if (synchronize && (radio_connected || radio_passcode)) {
        for (unsigned i = 0; i < sizeof(snapshot) / sizeof(snapshot[0]); ++i) {
            if (!preferred)
                memset(snapshot[i].payload, 0, sizeof(snapshot[i].payload));
            write_report(&snapshot[i]);
        }
    }
    radio_report_t report;
    for (unsigned i = 0; preferred && i < 4 && xQueueReceive(reports, &report, 0) == pdTRUE; ++i)
        write_report(&report);
}

static void handle_profile_request(TickType_t now) {
    taskENTER_CRITICAL();
    profile_request_t request = profile_request;
    if (request.slot && (paired_slots_known || now - request.created >= pdMS_TO_TICKS(5000)))
        profile_request.slot = 0;
    taskEXIT_CRITICAL();

    if (!request.slot || !paired_slots_known || now - request.created >= pdMS_TO_TICKS(5000))
        return;
    if (request.slot == SLOT_AUTO_PAIR) {
        if (paired_slots)
            return;
        request.slot = 1;
    }

    const bool paired = (paired_slots & (1U << (request.slot - 1))) != 0;
    // Connecting needs a bond. Pairing only uses an empty slot.
    if (paired == request.pair)
        return;

    if (radio_connected) {
        for (unsigned i = 0; i < sizeof(current) / sizeof(current[0]); ++i) {
            const radio_report_t release = {.type = current[i].type, .size = current[i].size};
            write_report(&release);
        }
        const radio_report_t disconnect = {.type = RADIO_COMMAND, .size = 2, .payload = {1, 6}};
        write_report(&disconnect);
        radio_connected = false;
        radio_passcode = false;
        route_reports();
        vTaskDelay(pdMS_TO_TICKS(250));
        drain_rx();
    }

    const radio_report_t command = {
        .type = RADIO_COMMAND, .size = 3,
        .payload = {1, request.pair ? 2 : 0, request.slot},
    };
    write_report(&command);
    // Requery after asynchronous pairing/status changes.
    paired_slots_known = false;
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
        route_reports();
        const TickType_t now = xTaskGetTickCount();
        if (!radio_present && now - last_query >= pdMS_TO_TICKS(1000)) {
            address_query();
            last_query = now;
        }

        if (radio_present && !paired_slots_known && now - last_slots_query >= pdMS_TO_TICKS(1000)) {
            query_paired_slots();
            last_slots_query = now;
        }
        if (radio_present)
            handle_profile_request(now);

        const bool vbus = studio_vbus_present();
        if (radio_present && (battery_requested || vbus != previous_vbus ||
                              now - last_measurement >= pdMS_TO_TICKS(5000))) {
            const uint16_t voltage = studio_battery_measure();
            if (voltage && (battery_requested || voltage != sent_battery)) {
                send_battery(voltage);
                sent_battery = voltage;
                battery_requested = false;
            }
            // Rate-limit retries when ADC readings fail.
            if (!voltage)
                battery_requested = false;
            previous_vbus = vbus;
            last_measurement = now;
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
    }
}

void studio_radio_start(void) {
    static StaticQueue_t queue;
    static uint8_t storage[REPORT_QUEUE_LENGTH * sizeof(radio_report_t)];
    static StaticTask_t task;
    static StackType_t stack[272];

    studio_battery_init();
    reports = xQueueCreateStatic(REPORT_QUEUE_LENGTH, sizeof(radio_report_t), storage, &queue);
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;
    (void)RCC->APB1ENR1;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_USART2RST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_USART2RST;
    RCC->CCIPR &= ~RCC_CCIPR_USART2SEL; // PCLK1, 40 MHz.
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFFUL << 8)) | (0x77UL << 8);
    GPIOA->OTYPER &= ~((1UL << 2) | (1UL << 3));
    GPIOA->PUPDR = (GPIOA->PUPDR & ~(0xFUL << 4)) | (1UL << 6);
    GPIOA->MODER = (GPIOA->MODER & ~(0xFUL << 4)) | (0xAUL << 4);
    USART2->BRR = (configCPU_CLOCK_HZ + 57600U) / 115200U;
    USART2->CR3 = USART_CR3_EIE;
    radio_worker = xTaskCreateStatic(radio_task, "studio-radio", sizeof(stack) / sizeof(stack[0]), NULL,
                                    TASK_PRIO_DEF, stack, &task);
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_IDLEIE | USART_CR1_UE;
    NVIC_SetPriority(USART2_IRQn, 6);
    NVIC_EnableIRQ(USART2_IRQn);
}
