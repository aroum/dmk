#include "studio_pointer.h"

#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "task.h"
#include "task_internal.h"

#define PAD_SCL STUDIO_PIN_B(8)
#define PAD_SDA STUDIO_PIN_B(9)
#define PAD_IRQ_MASK 0x0FUL
#define PAD_EVENT_REGISTER 0x17U
#define I2C_FAULTS (I2C_ISR_NACKF | I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR)

static TaskHandle_t pad_task;

static void pad_irq(uint32_t mask) {
    if (!(EXTI->PR1 & mask))
        return;
    EXTI->PR1 = mask;
    BaseType_t wake = pdFALSE;
    xTaskNotifyFromISR(pad_task, mask, eSetBits, &wake);
    portYIELD_FROM_ISR(wake);
}

void EXTI0_IRQHandler(void) { pad_irq(1UL << 0); }
void EXTI1_IRQHandler(void) { pad_irq(1UL << 1); }
void EXTI2_IRQHandler(void) { pad_irq(1UL << 2); }
void EXTI3_IRQHandler(void) { pad_irq(1UL << 3); }

static void i2c_enable(void) {
    // GPIOB AF4, open drain, external pull-ups on the pad bus.
    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~0xFFUL) | 0x44UL;
    GPIOB->OTYPER |= (1UL << 8) | (1UL << 9);
    GPIOB->PUPDR &= ~(0xFUL << 16);
    GPIOB->MODER = (GPIOB->MODER & ~(0xFUL << 16)) | (0xAUL << 16);
    // HSI16, 250 ns timing quanta, approximately 100 kHz.
    I2C1->TIMINGR = (3UL << I2C_TIMINGR_PRESC_Pos) | (4UL << I2C_TIMINGR_SCLDEL_Pos) |
                    (1UL << I2C_TIMINGR_SDADEL_Pos) | (17UL << I2C_TIMINGR_SCLH_Pos) | 19UL;
    I2C1->CR1 = I2C_CR1_PE;
}

static bool wait_flag(uint32_t flag, TickType_t started) {
    const uint32_t spin_start = DWT->CYCCNT;
    for (;;) {
        const uint32_t status = I2C1->ISR;
        if (status & I2C_FAULTS)
            return false;
        if (status & flag)
            return true;
        // Some sleeping pads stretch above half a second. Leave the peripheral
        // running while SCL is held and let the keyboard and USB tasks run.
        if (xTaskGetTickCount() - started >= pdMS_TO_TICKS(1000) && hal_gpio_get(PAD_SCL))
            return false;
        if (DWT->CYCCNT - spin_start >= configCPU_CLOCK_HZ / 20000U)
            vTaskDelay(pdMS_TO_TICKS(1));
    }
}

static void wait_scl_release(void) {
    while (!hal_gpio_get(PAD_SCL))
        vTaskDelay(pdMS_TO_TICKS(1));
}

static void recover_bus(void) {
    // NACK normally finishes with an automatic STOP. Let it finish before
    // taking over the pins, and skip clock pulses if the bus is already idle.
    if (I2C1->ISR & I2C_ISR_NACKF) {
        const TickType_t started = xTaskGetTickCount();
        while ((I2C1->ISR & I2C_ISR_BUSY) && xTaskGetTickCount() - started < pdMS_TO_TICKS(10))
            vTaskDelay(pdMS_TO_TICKS(1));
        if (!(I2C1->ISR & I2C_ISR_BUSY) && hal_gpio_get(PAD_SCL) && hal_gpio_get(PAD_SDA)) {
            I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
            return;
        }
    }
    wait_scl_release();
    I2C1->CR1 = 0;
    hal_gpio_init(PAD_SCL);
    hal_gpio_init(PAD_SDA);
    hal_gpio_set_dir(PAD_SCL, true);
    hal_gpio_set_open_drain(PAD_SCL);
    hal_gpio_set_dir(PAD_SDA, true);
    hal_gpio_set_open_drain(PAD_SDA);
    for (unsigned clocks = 0; clocks < 9 && !hal_gpio_get(PAD_SDA); ++clocks) {
        hal_gpio_put(PAD_SCL, false);
        hal_sleep_us(5);
        hal_gpio_put(PAD_SCL, true);
        wait_scl_release();
        hal_sleep_us(5);
    }
    // STOP: raise SDA while SCL is high, even if a target needed clock pulses.
    hal_gpio_put(PAD_SCL, false);
    hal_gpio_put(PAD_SDA, false);
    hal_sleep_us(5);
    hal_gpio_put(PAD_SCL, true);
    wait_scl_release();
    hal_sleep_us(5);
    hal_gpio_put(PAD_SDA, true);
    i2c_enable();
}

static bool read_event(uint8_t address, uint8_t frame[STUDIO_PAD_FRAME_SIZE]) {
    if (I2C1->ISR & I2C_ISR_BUSY)
        return false;

    const uint32_t target = (uint32_t)address << 1;
    const TickType_t started = xTaskGetTickCount();
    I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF | I2C_ICR_BERRCF | I2C_ICR_ARLOCF | I2C_ICR_OVRCF;
    I2C1->CR2 = target | (1UL << I2C_CR2_NBYTES_Pos) | I2C_CR2_START;
    if (!wait_flag(I2C_ISR_TXIS, started))
        return false;
    I2C1->TXDR = PAD_EVENT_REGISTER;
    if (!wait_flag(I2C_ISR_TC, started))
        return false;

    I2C1->CR2 = target | (STUDIO_PAD_FRAME_SIZE << I2C_CR2_NBYTES_Pos) |
                I2C_CR2_START | I2C_CR2_RD_WRN | I2C_CR2_AUTOEND;
    for (unsigned i = 0; i < STUDIO_PAD_FRAME_SIZE; ++i) {
        if (!wait_flag(I2C_ISR_RXNE, started))
            return false;
        frame[i] = (uint8_t)I2C1->RXDR;
    }
    if (!wait_flag(I2C_ISR_STOPF, started))
        return false;
    I2C1->ICR = I2C_ICR_STOPCF;
    return true;
}

static uint8_t peak_pad_delta[4];

static void pads_task(void *argument) {
    (void)argument;
    static const uint8_t interrupt_pins[] = {2, 3, 1, 0};
    uint32_t pending = ~GPIOB->IDR & PAD_IRQ_MASK;
    for (;;) {
        for (unsigned pad = 0; pad < sizeof(interrupt_pins); ++pad) {
            const uint8_t pin = interrupt_pins[pad];
            if (!(pending & (1UL << pin)) || hal_gpio_get(STUDIO_PIN_B(pin)))
                continue;
            uint8_t frame[STUDIO_PAD_FRAME_SIZE];
            if (!read_event(0x08U + pad, frame)) {
                recover_bus();
                continue;
            }
            const int16_t delta = studio_pad_step(frame);
            if (delta == 0)
                continue;
            // Track the peak slide delta for calibration diagnostics.
            const uint8_t mag = delta < 0 ? (uint8_t)-delta : (uint8_t)delta;
            if (mag > peak_pad_delta[pad])
                peak_pad_delta[pad] = mag;
            // Slider deadzone: ignore sub-threshold slide deltas.
            const uint8_t dz = studio_pointer_slider_deadzone_raw(pad);
            if (dz && (int32_t)delta * delta < (int32_t)dz * dz)
                continue;
            // Side strips slide up/down; the two front strips slide left/right.
            // Each (pad, direction) is a distinct remappable virtual key.
            const bool positive = delta > 0;
            uint8_t gesture;
            if (pad == 0)
                gesture = positive ? STUDIO_PAD_GESTURE_P0_UP : STUDIO_PAD_GESTURE_P0_DOWN;
            else if (pad == 3)
                gesture = positive ? STUDIO_PAD_GESTURE_P3_UP : STUDIO_PAD_GESTURE_P3_DOWN;
            else if (pad == 1)
                gesture = positive ? STUDIO_PAD_GESTURE_P1_RIGHT : STUDIO_PAD_GESTURE_P1_LEFT;
            else
                gesture = positive ? STUDIO_PAD_GESTURE_P2_RIGHT : STUDIO_PAD_GESTURE_P2_LEFT;
            studio_pad_scroll_pulse(gesture);
        }
        pending = 0;
        xTaskNotifyWait(0, UINT32_MAX, &pending, portMAX_DELAY);
    }
}

void studio_pads_diagnostics(uint8_t data[4]) {
    for (unsigned pad = 0; pad < 4; ++pad) {
        data[pad] = peak_pad_delta[pad];
        peak_pad_delta[pad] = 0;
    }
}

void studio_pads_start(void) {
    static StaticTask_t task;
    static StackType_t stack[224];

    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_I2C1EN;
    (void)RCC->APB1ENR1;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_I2C1RST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_I2C1RST;
    RCC->CCIPR = (RCC->CCIPR & ~RCC_CCIPR_I2C1SEL) | RCC_CCIPR_I2C1SEL_1;
    i2c_enable();

    for (unsigned pin = 0; pin < 4; ++pin) {
        hal_gpio_init(STUDIO_PIN_B(pin));
        hal_gpio_pull_up(STUDIO_PIN_B(pin));
    }
    taskENTER_CRITICAL();
    EXTI->IMR1 &= ~PAD_IRQ_MASK;
    taskEXIT_CRITICAL();
    SYSCFG->EXTICR[0] = 0x1111; // EXTI0–3 on GPIOB.
    EXTI->RTSR1 &= ~PAD_IRQ_MASK;
    EXTI->FTSR1 |= PAD_IRQ_MASK;
    EXTI->PR1 = PAD_IRQ_MASK;

    pad_task = xTaskCreateStatic(pads_task, "studio-pads", sizeof(stack) / sizeof(stack[0]), NULL,
                               TASK_PRIO_DEF, stack, &task);
    taskENTER_CRITICAL();
    EXTI->IMR1 |= PAD_IRQ_MASK;
    taskEXIT_CRITICAL();
    for (IRQn_Type irq = EXTI0_IRQn; irq <= EXTI3_IRQn; ++irq) {
        NVIC_SetPriority(irq, 6);
        NVIC_EnableIRQ(irq);
    }
}
