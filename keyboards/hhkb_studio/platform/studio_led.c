#include "studio_led.h"
#include "studio_clock.h"

#include "hal_gpio.h"
#include "stm32l4xx.h"

#include <stdbool.h>

// PA4..PA7 select LED 1..4, PA8..PA10 are R/G/B, PA14 is the rail gate.
#define LED_SELECT_MASK (0x0FUL << 4)
#define LED_COLOR_MASK (0x07UL << 8)
#define LED_RAIL (1UL << 14)

// TIM1 PWM dimming uses ~1 kHz and 8-bit brightness. The color lines stay
// open-drain; an active-low PWM LOW sinks current and lights the LED.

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

    TIM1->CR1 = TIM_CR1_URS;
    TIM1->PSC = STUDIO_LED_PWM_PRESCALER;
    TIM1->ARR = STUDIO_LED_PWM_RELOAD;
    TIM1->CCR1 = 0;
    TIM1->CCR2 = 0;
    TIM1->CCR3 = 0;

    // PWM mode 1 on channels 1..3.
    TIM1->CCMR1 = (6UL << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE | (6UL << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM1->CCMR2 = (6UL << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE;

    // Enable CH1..CH3 with active-low polarity so an open-drain LOW = LED on.
    TIM1->CCER = TIM_CCER_CC1E | TIM_CCER_CC1P | TIM_CCER_CC2E | TIM_CCER_CC2P | TIM_CCER_CC3E | TIM_CCER_CC3P;

    TIM1->BDTR = TIM_BDTR_MOE;
    TIM1->EGR = TIM_EGR_UG;
    TIM1->CR1 |= TIM_CR1_CEN;
    NVIC_SetPriority(TIM1_UP_TIM16_IRQn, 7);
    NVIC_EnableIRQ(TIM1_UP_TIM16_IRQn);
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

static uint32_t scan_colors[STUDIO_LED_COUNT];
static unsigned scan_led;

static void drive_leds(uint8_t mask, uint32_t rgb) {
    GPIOA->BSRR = LED_SELECT_MASK;
    TIM1->CCR1 = (rgb >> 16) & 0xFF;
    TIM1->CCR2 = (rgb >> 8) & 0xFF;
    TIM1->CCR3 = rgb & 0xFF;
    if (mask) {
        // Load the new PWM values with all selects released. URS keeps this
        // update from generating a second timer interrupt.
        TIM1->EGR = TIM_EGR_UG;
        GPIOA->BSRR = LED_RAIL;
        GPIOA->BSRR = (uint32_t)mask << (4 + 16);
    } else {
        GPIOA->BSRR = LED_RAIL << 16;
    }
}

void TIM1_UP_TIM16_IRQHandler(void) {
    TIM1->SR = 0;
    if (!(TIM1->DIER & TIM_DIER_UIE))
        return;
    // Blank the selects before changing the common R/G/B lines.
    for (unsigned i = 0; i < STUDIO_LED_COUNT; ++i) {
        scan_led = (scan_led + 1U) % STUDIO_LED_COUNT;
        if (scan_colors[scan_led]) {
            drive_leds(1U << scan_led, scan_colors[scan_led]);
            break;
        }
    }
}

static void show_static(uint8_t mask, uint32_t rgb) {
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    TIM1->DIER = 0;
    drive_leds(mask, rgb);
    __set_PRIMASK(primask);
}

void studio_led_set_frame(const uint32_t colors[STUDIO_LED_COUNT]) {
    uint8_t mask = 0;
    uint32_t rgb = 0;
    bool multiplex = false;
    for (unsigned led = 0; led < STUDIO_LED_COUNT; ++led) {
        if (colors[led]) {
            multiplex |= rgb && rgb != colors[led];
            rgb = colors[led];
            mask |= 1U << led;
        }
    }
    if (!multiplex) {
        show_static(mask, rgb);
        return;
    }

    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    for (unsigned led = 0; led < STUDIO_LED_COUNT; ++led)
        scan_colors[led] = colors[led];
    if (!(TIM1->DIER & TIM_DIER_UIE)) {
        GPIOA->BSRR = LED_SELECT_MASK;
        TIM1->SR = 0;
        TIM1->DIER = TIM_DIER_UIE;
    }
    __set_PRIMASK(primask);
}

void studio_led_set_brightness(uint8_t led_mask, uint8_t color_mask, uint8_t brightness) {
    const uint32_t red = (color_mask & STUDIO_LED_RED) ? brightness : 0;
    const uint32_t green = (color_mask & STUDIO_LED_GREEN) ? brightness : 0;
    const uint32_t blue = (color_mask & STUDIO_LED_BLUE) ? brightness : 0;
    show_static(led_mask, (red << 16) | (green << 8) | blue);
}

void studio_led_set(uint8_t led_mask, uint8_t color_mask) {
    studio_led_set_brightness(led_mask, color_mask, 255);
}
