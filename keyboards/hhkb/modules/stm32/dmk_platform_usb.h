#pragma once

#define DMK_USB_ENUMERATION_WAIT_MS 1

#ifdef HHKB_HYBRID
#include "hybrid.h"
#include "stm32l072xx.h"

static inline bool dmk_usb_platform_clock_ready(void) {
    return SystemCoreClock == 32000000U;
}

static inline void dmk_usb_platform_disable(void) {
    USB->CNTR = USB_CNTR_FRES | USB_CNTR_PDWN;
    RCC->APB1ENR &= ~(RCC_APB1ENR_USBEN | RCC_APB1ENR_CRSEN);
    RCC->CRRCR &= ~RCC_CRRCR_HSI48ON;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    SYSCFG->CFGR3 &=
        ~(SYSCFG_CFGR3_ENREF_HSI48 | SYSCFG_CFGR3_ENBUF_VREFINT_ADC | SYSCFG_CFGR3_ENBUF_SENSOR_ADC);
}

static inline void dmk_usb_platform_enable(void) {
    SYSCFG->CFGR3 |= SYSCFG_CFGR3_ENREF_HSI48;
    RCC->CRRCR |= RCC_CRRCR_HSI48ON;
    while (!(RCC->CRRCR & RCC_CRRCR_HSI48RDY)) {
    }
    RCC->APB1ENR |= RCC_APB1ENR_USBEN | RCC_APB1ENR_CRSEN;
}
#endif
