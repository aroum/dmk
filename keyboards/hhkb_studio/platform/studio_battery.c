#include "studio_clock.h"
#include "studio_radio.h"

#include "FreeRTOS.h"
#include "hal_gpio.h"
#include "task.h"

#define DIVIDER_ENABLE (1UL << 2)
#define BATTERY_CHANNEL 5U

bool studio_vbus_present(void) {
    return hal_gpio_get(STUDIO_PIN_C(5));
}

void studio_battery_init(void) {
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIODEN | RCC_AHB2ENR_ADCEN;
    (void)RCC->AHB2ENR;
    GPIOD->OTYPER |= DIVIDER_ENABLE;
    GPIOD->BSRR = DIVIDER_ENABLE;
    GPIOD->PUPDR &= ~(3UL << 4);
    GPIOD->MODER = (GPIOD->MODER & ~(3UL << 4)) | (1UL << 4);
    GPIOA->MODER |= 3UL;
    GPIOA->PUPDR &= ~3UL;
    // Keep the synchronous ADC clock at 20 MHz in both clock modes.
    ADC1_COMMON->CCR = ADC_CCR_CKMODE_1 | (STUDIO_ADC_DIVIDER == 4U ? ADC_CCR_CKMODE_0 : 0U);
}

static bool wait_change(volatile uint32_t *reg, uint32_t mask, bool set) {
    const uint32_t start = DWT->CYCCNT;
    do {
        if (((*reg & mask) != 0) == set)
            return true;
    } while (DWT->CYCCNT - start < configCPU_CLOCK_HZ / 2000U);
    return false;
}

uint16_t studio_battery_measure(void) {
    if (studio_vbus_present())
        return 600;

    ADC1->CR = ADC_CR_ADVREGEN;
    hal_sleep_us(25);
    ADC1->CR |= ADC_CR_ADCAL;
    uint16_t centivolts = 0;
    if (!wait_change(&ADC1->CR, ADC_CR_ADCAL, false))
        goto power_down;

    ADC1->CFGR = ADC_CFGR_RES_0; // The stock conversion uses 10-bit samples.
    ADC1->SMPR1 = ADC_SMPR1_SMP5;
    ADC1->SQR1 = BATTERY_CHANNEL << ADC_SQR1_SQ1_Pos;
    ADC1->ISR = ADC_ISR_ADRDY;
    ADC1->CR |= ADC_CR_ADEN;
    if (!wait_change(&ADC1->ISR, ADC_ISR_ADRDY, true))
        goto power_down;

    GPIOD->BSRR = DIVIDER_ENABLE << 16;
    vTaskDelay(pdMS_TO_TICKS(10));
    unsigned sum = 0, minimum = 1023, maximum = 0;
    for (unsigned i = 0; i < 10; ++i) {
        ADC1->CR |= ADC_CR_ADSTART;
        if (!wait_change(&ADC1->ISR, ADC_ISR_EOC, true))
            goto power_down;
        const unsigned sample = ADC1->DR;
        sum += sample;
        if (sample < minimum)
            minimum = sample;
        if (sample > maximum)
            maximum = sample;
    }
    centivolts = studio_battery_centivolts(sum - minimum - maximum);

power_down:
    GPIOD->BSRR = DIVIDER_ENABLE;
    if (ADC1->CR & ADC_CR_ADSTART) {
        ADC1->CR |= ADC_CR_ADSTP;
        wait_change(&ADC1->CR, ADC_CR_ADSTART, false);
    }
    if (ADC1->CR & ADC_CR_ADEN) {
        ADC1->CR |= ADC_CR_ADDIS;
        wait_change(&ADC1->CR, ADC_CR_ADEN, false);
    }
    ADC1->CR = ADC_CR_DEEPPWD;
    return studio_vbus_present() ? 600 : centivolts;
}
