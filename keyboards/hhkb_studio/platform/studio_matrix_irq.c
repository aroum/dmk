#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "task.h"

// PB0–PB3 carry pad interrupts and PB5 carries the PS/2 clock. EXTI can
// select only one port per line. TIM6 samples the conflicting columns
// while the matrix waits with all rows asserted.
#define SHARED_EXTI_LINES 0x002FUL
#define COLUMN_PORT_OFFSET 32U
#define MATRIX_IRQ_PRIORITY 6U

static uint32_t columns;
static uint32_t exti_columns;
static bool sense_high;
static volatile bool armed;
static bool (*wake_matrix)(void);

void studio_ps2_clock_irq(void);

static uint32_t active_columns(void) {
    const uint32_t levels = GPIOC->IDR;
    return (sense_high ? levels : ~levels) & columns;
}

// Only this parked state has every row asserted. The idle task also runs
// between ordinary scans, when probing the columns cannot find every key.
// Caller must mask interrupts across this check and STOP entry.
bool studio_matrix_wake_ready(void) {
    return armed;
}

// Whether any key is currently pressed (rows asserted while the matrix waits
// for a press). Used by the power-saving STOP loop to probe for a wake key.
bool studio_matrix_any_pressed(void) {
    return active_columns() != 0;
}

// Preserve an EXTI press that was released before the periodic level probe.
// TIM6-only columns still require a press spanning a polling instant.
bool studio_matrix_wake_pending(void) {
    return armed && (active_columns() || (EXTI->PR1 & exti_columns));
}

static void disarm(void) {
    armed = false;
    EXTI->IMR1 &= ~exti_columns;
    EXTI->PR1 = exti_columns;
    TIM6->CR1 &= ~TIM_CR1_CEN;
    TIM6->SR = 0;
    NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
}

static void notify_matrix(void) {
    disarm();
    portYIELD_FROM_ISR(wake_matrix() ? pdTRUE : pdFALSE);
}

static void handle_exti(uint32_t group) {
    if (armed && (EXTI->PR1 & exti_columns & group))
        notify_matrix();
}

void EXTI4_IRQHandler(void) {
    handle_exti(1UL << 4);
}

void EXTI9_5_IRQHandler(void) {
    studio_ps2_clock_irq();
    handle_exti(0x03E0UL);
}

void EXTI15_10_IRQHandler(void) {
    handle_exti(0xFC00UL);
}

void TIM6_DAC_IRQHandler(void) {
    TIM6->SR = 0;
    if (armed && active_columns())
        notify_matrix();
}

void hal_gpio_level_irq_init(const pin_t *pins, size_t count, bool active_high, bool (*callback)(void)) {
    columns = 0;
    for (size_t i = 0; i < count; ++i) {
        configASSERT(pins[i] >= COLUMN_PORT_OFFSET && pins[i] < COLUMN_PORT_OFFSET + 16U);
        columns |= 1UL << (pins[i] - COLUMN_PORT_OFFSET);
    }
    wake_matrix = callback;
    sense_high = active_high;
    exti_columns = columns & ~SHARED_EXTI_LINES;

    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM6EN;
    (void)RCC->APB1ENR1;
    (void)RCC->APB2ENR;
    disarm();
    for (unsigned line = 0; line < 16; ++line) {
        if (exti_columns & (1UL << line)) {
            const unsigned shift = 4U * (line % 4U);
            const unsigned index = line / 4U;
            SYSCFG->EXTICR[index] = (SYSCFG->EXTICR[index] & ~(0xFUL << shift)) | (2UL << shift);
        }
    }
    EXTI->RTSR1 = (EXTI->RTSR1 & ~exti_columns) | (active_high ? exti_columns : 0U);
    EXTI->FTSR1 = (EXTI->FTSR1 & ~exti_columns) | (active_high ? 0U : exti_columns);

    // APB1 runs at HCLK on Studio. Sample levels every millisecond.
    TIM6->CR1 = TIM_CR1_URS;
    TIM6->PSC = STUDIO_TIM6_PRESCALER;
    TIM6->ARR = STUDIO_TIM6_RELOAD;
    TIM6->EGR = TIM_EGR_UG;
    TIM6->SR = 0;
    TIM6->DIER = TIM_DIER_UIE;

    static const IRQn_Type irqs[] = {EXTI4_IRQn, EXTI9_5_IRQn, EXTI15_10_IRQn, TIM6_DAC_IRQn};
    for (size_t i = 0; i < sizeof(irqs) / sizeof(irqs[0]); ++i) {
        NVIC_SetPriority(irqs[i], MATRIX_IRQ_PRIORITY);
        NVIC_EnableIRQ(irqs[i]);
    }
}

void hal_gpio_level_irq_enable(bool enabled) {
    disarm();
    if (enabled) {
        armed = true;
        EXTI->IMR1 |= exti_columns;
        TIM6->CNT = 0;
        TIM6->CR1 |= TIM_CR1_CEN;
        // A key already held when EXTI is armed must wake the task too.
        if (active_columns())
            NVIC_SetPendingIRQ(TIM6_DAC_IRQn);
    }
}
