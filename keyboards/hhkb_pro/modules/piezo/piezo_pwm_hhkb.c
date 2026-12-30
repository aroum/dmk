#include "piezo_pwm.h"
#include "stm32l072xx.h"

enum { PIEZO_PB4 = 4, PIEZO_TIM3_AF = 2 };

void piezo_pwm_init(void) {
    RCC->IOPENR |= RCC_IOPENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
    (void)RCC->APB1ENR;

    // Select the GPIO route for channel 1 instead of its default USB SOF route.
    TIM3->OR |= TIM3_OR_TI1_RMP;
    TIM3->CR1 = TIM_CR1_ARPE;
    TIM3->CCR1 = 0;
    TIM3->CCMR1 = TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1PE;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CCER = TIM_CCER_CC1E;

    // On Hybrid this pad is Nordic SPI MISO. Classic uses TIM3_CH1 on AF2.
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~(15u << (4 * PIEZO_PB4))) | (PIEZO_TIM3_AF << (4 * PIEZO_PB4));
    GPIOB->MODER = (GPIOB->MODER & ~(3u << (2 * PIEZO_PB4))) | (2u << (2 * PIEZO_PB4));
}

void piezo_pwm_set(uint64_t frequency_microhz, uint8_t velocity) {
    if (!frequency_microhz) {
        TIM3->CR1 &= ~TIM_CR1_CEN;
        TIM3->CCR1 = 0;
        TIM3->EGR = TIM_EGR_UG;
        return;
    }

    // Classic runs APB1 at SystemCoreClock with no APB prescaler.
    uint32_t cycles = (SystemCoreClock * UINT64_C(1000000) + frequency_microhz / 2) / frequency_microhz;
    uint32_t divider = (cycles + 65535u) / 65536u;
    uint32_t period = (cycles + divider / 2) / divider;
    // Latch all three parameters at the next period boundary when bending a held note.
    uint32_t control = TIM3->CR1;
    TIM3->CR1 = control | TIM_CR1_UDIS;
    TIM3->PSC = divider - 1;
    TIM3->ARR = period - 1;
    TIM3->CCR1 = piezo_pwm_level(period, velocity);
    TIM3->CR1 = control;
    if (!(control & TIM_CR1_CEN)) {
        TIM3->EGR = TIM_EGR_UG;
        TIM3->CR1 = control | TIM_CR1_CEN;
    }
}
