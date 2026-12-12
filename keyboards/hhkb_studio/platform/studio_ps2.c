#include "studio_pointer.h"

#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "queue.h"
#include "task.h"
#include "task_internal.h"

#define PS2_CLOCK STUDIO_PIN_B(5)
#define PS2_DATA STUDIO_PIN_B(4)
#define PS2_POWER STUDIO_PIN_A(1)
#define PS2_CLOCK_LINE (1UL << 5)
#define PS2_GAP_CYCLES (2U * (configCPU_CLOCK_HZ / 1000U))
#define PS2_FRAME_ERROR 0x100U
#define PS2_WIRE_ACK 0x101U
#define PS2_QUEUE_LENGTH 24

typedef struct {
    uint32_t cycle;
    uint16_t value;
    uint16_t sequence;
} ps2_sample_t;

static StaticQueue_t queue_state;
static uint8_t queue_storage[PS2_QUEUE_LENGTH * sizeof(ps2_sample_t)];
static QueueHandle_t samples;
static uint16_t sequence;
static volatile uint16_t tx_frame;
static volatile uint8_t tx_remaining;
static uint16_t rx_frame;
static uint8_t rx_bits;
static uint32_t last_edge;

static void publish(uint16_t value, uint32_t now) {
    const ps2_sample_t sample = {.cycle = now, .value = value, .sequence = ++sequence};
    BaseType_t wake = pdFALSE;
    xQueueSendFromISR(samples, &sample, &wake);
    portYIELD_FROM_ISR(wake);
}

void studio_ps2_clock_irq(void) {
    if (!(EXTI->PR1 & EXTI->IMR1 & PS2_CLOCK_LINE))
        return;
    EXTI->PR1 = PS2_CLOCK_LINE;
    const uint32_t now = DWT->CYCCNT;

    if (tx_remaining) {
        // Change host data on falling edges; the device samples rising edges.
        if (--tx_remaining) {
            hal_gpio_put(PS2_DATA, (tx_frame & 1U) != 0);
            tx_frame >>= 1;
        } else {
            publish(hal_gpio_get(PS2_DATA) ? PS2_FRAME_ERROR : PS2_WIRE_ACK, now);
        }
        return;
    }

    if (now - last_edge > PS2_GAP_CYCLES) {
        rx_bits = 0;
        rx_frame = 0;
    }
    last_edge = now;
    const bool data_high = hal_gpio_get(PS2_DATA);
    if (!rx_bits && data_high)
        return;
    rx_frame |= (uint16_t)data_high << rx_bits;
    if (++rx_bits == 11) {
        uint8_t byte;
        publish(studio_ps2_byte(rx_frame, &byte) ? byte : PS2_FRAME_ERROR, now);
        rx_bits = 0;
        rx_frame = 0;
    }
}

static bool receive_value(uint16_t wanted, TickType_t timeout) {
    ps2_sample_t sample;
    return xQueueReceive(samples, &sample, timeout) == pdTRUE && sample.value == wanted;
}

static void clock_irq_enable(bool enabled) {
    // IMR1 is also changed by the matrix scanner and its IRQ.
    taskENTER_CRITICAL();
    if (enabled) {
        EXTI->PR1 = PS2_CLOCK_LINE;
        EXTI->IMR1 |= PS2_CLOCK_LINE;
    } else {
        EXTI->IMR1 &= ~PS2_CLOCK_LINE;
    }
    taskEXIT_CRITICAL();
}

static bool command(uint8_t value) {
    clock_irq_enable(false);
    hal_gpio_put(PS2_CLOCK, false);
    hal_sleep_us(120);
    xQueueReset(samples);
    rx_bits = 0;
    rx_frame = 0;
    // Data, odd parity and released stop precede the device's wire ACK.
    tx_frame = value | ((!__builtin_parity((unsigned)value)) << 8) | (1U << 9);
    tx_remaining = 11;
    hal_gpio_put(PS2_DATA, false);
    clock_irq_enable(true);
    hal_gpio_put(PS2_CLOCK, true);

    const bool ok = receive_value(PS2_WIRE_ACK, pdMS_TO_TICKS(30)) &&
                    receive_value(0xFA, pdMS_TO_TICKS(50));
    if (!ok) {
        clock_irq_enable(false);
        tx_remaining = 0;
        hal_gpio_put(PS2_DATA, true);
    }
    return ok;
}

static void ps2_task(void *argument) {
    (void)argument;
    for (;;) {
        hal_gpio_put(PS2_POWER, false);
        vTaskDelay(pdMS_TO_TICKS(300));
        if (command(0xFF) && receive_value(0xAA, pdMS_TO_TICKS(750)) &&
            receive_value(0x00, pdMS_TO_TICKS(100)) && command(0xF4)) {
            break;
        }
        clock_irq_enable(false);
        hal_gpio_put(PS2_POWER, true);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    uint8_t packet[3], length = 0;
    ps2_sample_t previous = {0}, sample;
    static bool stick_pressed = false;
    for (;;) {
        if (xQueueReceive(samples, &sample, portMAX_DELAY) != pdTRUE)
            continue;
        if ((uint16_t)(sample.sequence - previous.sequence) != 1 ||
            sample.cycle - previous.cycle > 4U * PS2_GAP_CYCLES)
            length = 0;
        previous = sample;
        if (sample.value > UINT8_MAX) {
            length = 0;
            continue;
        }
        if (length == 0 && !(sample.value & 0x08))
            continue;
        packet[length++] = (uint8_t)sample.value;
        if (length == sizeof(packet)) {
            int16_t x, y;
            if (studio_ps2_motion(packet, &x, &y)) {
                studio_pointing_motion(x, y);
                // The stick reports its press (tap-to-click) in the PS/2 button
                // bits. Any button transition maps to the synthetic stick click.
                const bool pressed = (packet[0] & 0x07) != 0;
                if (pressed != stick_pressed) {
                    stick_pressed = pressed;
                    studio_pointing_button(pressed);
                }
            }
            length = 0;
        }
    }
}

void studio_ps2_start(void) {
    static StaticTask_t task;
    static StackType_t stack[192];

    samples = xQueueCreateStatic(PS2_QUEUE_LENGTH, sizeof(ps2_sample_t), queue_storage, &queue_state);
    hal_gpio_init(PS2_POWER);
    hal_gpio_set_dir(PS2_POWER, true);
    hal_gpio_init(PS2_CLOCK);
    hal_gpio_set_dir(PS2_CLOCK, true);
    hal_gpio_set_open_drain(PS2_CLOCK);
    hal_gpio_pull_up(PS2_CLOCK);
    hal_gpio_init(PS2_DATA);
    hal_gpio_set_dir(PS2_DATA, true);
    hal_gpio_set_open_drain(PS2_DATA);
    hal_gpio_pull_up(PS2_DATA);

    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    SYSCFG->EXTICR[1] = (SYSCFG->EXTICR[1] & ~SYSCFG_EXTICR2_EXTI5) | SYSCFG_EXTICR2_EXTI5_PB;
    EXTI->RTSR1 &= ~PS2_CLOCK_LINE;
    EXTI->FTSR1 |= PS2_CLOCK_LINE;
    clock_irq_enable(false);
    EXTI->PR1 = PS2_CLOCK_LINE;
    NVIC_SetPriority(EXTI9_5_IRQn, 6);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    xTaskCreateStatic(ps2_task, "studio-ps2", sizeof(stack) / sizeof(stack[0]), NULL,
                      TASK_PRIO_DEF, stack, &task);
}
