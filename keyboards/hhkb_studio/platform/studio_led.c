#include "studio_led.h"

#include "hal_gpio.h"
#include "stm32l4xx.h"

// PA4..PA7 select LED 1..4, PA8..PA10 are R/G/B, PA14 is the rail gate.
#define LED_SELECT_MASK (0x0FUL << 4)
#define LED_COLOR_MASK (0x07UL << 8)
#define LED_RAIL (1UL << 14)

// TIM1 PWM dimming: ~1 kHz (40 MHz / 156 / 256), 8-bit brightness. The color
// lines stay open-drain; an active-low PWM LOW sinks current and lights the LED.
#define LED_PWM_PRESCALER 155U
#define LED_PWM_ARR 255U

static void configure_open_drain(uint8_t pin) {
    // Contract: write ODR first, then OTYPER, OSPEEDR, PUPDR, AFR, and MODER
    // last, so the pin never passes through push-pull HIGH. The caller has
    // already released the pin (ODR = 1).
    const uint32_t mode_mask = 3UL << (pin * 2U);
    GPIOA->OTYPER |= 1UL << pin;
    GPIOA->OSPEEDR &= ~mode_mask;
    GPIOA->PUPDR &= ~mode_mask;
    GPIOA->MODER = (GPIOA->MODER & ~mode_mask) | (1UL << (pin * 2U));
}

static void tim1_pwm_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    (void)RCC->APB2ENR;

    TIM1->CR1 = 0;
    TIM1->PSC = LED_PWM_PRESCALER;
    TIM1->ARR = LED_PWM_ARR;
    TIM1->CCR1 = 0;
    TIM1->CCR2 = 0;
    TIM1->CCR3 = 0;

    // PWM mode 1 on channels 1..3.
    TIM1->CCMR1 = (6UL << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE |
                  (6UL << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM1->CCMR2 = (6UL << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE;

    // Enable CH1..CH3 with active-low polarity so an open-drain LOW = LED on.
    TIM1->CCER = TIM_CCER_CC1E | TIM_CCER_CC1P |
                 TIM_CCER_CC2E | TIM_CCER_CC2P |
                 TIM_CCER_CC3E | TIM_CCER_CC3P;

    TIM1->BDTR = TIM_BDTR_MOE;
    TIM1->EGR = TIM_EGR_UG;
    TIM1->CR1 = TIM_CR1_CEN;
}

void studio_led_init(void) {
    // Release every open-drain pin and drop the rail before changing modes.
    GPIOA->ODR = (GPIOA->ODR | LED_SELECT_MASK | LED_COLOR_MASK) & ~LED_RAIL;

    for (unsigned pin = 4; pin <= 10; ++pin)
        configure_open_drain(pin);

    // PA14 rail: push-pull output, no pull, low speed, starts LOW (off).
    const uint32_t rail_mask = 3UL << (14 * 2U);
    GPIOA->OTYPER &= ~LED_RAIL;
    GPIOA->OSPEEDR &= ~rail_mask;
    GPIOA->PUPDR &= ~rail_mask;
    GPIOA->MODER = (GPIOA->MODER & ~rail_mask) | (1UL << (14 * 2U));

    // PA8..PA10 → TIM1_CH1..CH3 (AF1), keeping the open-drain mode set above.
    for (unsigned pin = 8; pin <= 10; ++pin) {
        const unsigned shift = (pin - 8U) * 4U;
        GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFUL << shift)) | (1UL << shift);
        GPIOA->MODER = (GPIOA->MODER & ~(3UL << (pin * 2U))) | (2UL << (pin * 2U));
    }

    tim1_pwm_init();
}

void studio_led_set_brightness(uint8_t led_mask, uint8_t color_mask, uint8_t brightness) {
    uint32_t select_bits = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (led_mask & (1U << i))
            select_bits |= 1UL << (4 + i);
    }

    if (!led_mask) {
        // Turn every LED off: release selects, zero PWM, drop the rail.
        GPIOA->BSRR = LED_SELECT_MASK;
        TIM1->CCR1 = TIM1->CCR2 = TIM1->CCR3 = 0;
        GPIOA->BSRR = LED_RAIL << 16;
        return;
    }

    GPIOA->BSRR = LED_RAIL;             // Rail on first.
    GPIOA->BSRR = LED_SELECT_MASK;      // Release all selects.
    GPIOA->BSRR = select_bits << 16;    // Drive the requested selects low.

    TIM1->CCR1 = (color_mask & STUDIO_LED_RED) ? brightness : 0;
    TIM1->CCR2 = (color_mask & STUDIO_LED_GREEN) ? brightness : 0;
    TIM1->CCR3 = (color_mask & STUDIO_LED_BLUE) ? brightness : 0;
}

void studio_led_set(uint8_t led_mask, uint8_t color_mask) {
    studio_led_set_brightness(led_mask, color_mask, 255);
}
