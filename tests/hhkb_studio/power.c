#include <assert.h>
#include <string.h>
#include "../../keyboards/hhkb_studio/platform/studio_clock.h"
#include "../../keyboards/hhkb_studio/platform/studio_power.c"

#ifdef STUDIO_CLOCK_80MHZ
_Static_assert(STUDIO_HCLK_HZ == 80000000U && STUDIO_FLASH_WAIT_STATES == 4U, "80 MHz clock");
_Static_assert(STUDIO_RADIO_BRR == 694U, "80 MHz USART2 baud divider");
#else
_Static_assert(STUDIO_HCLK_HZ == 40000000U && STUDIO_FLASH_WAIT_STATES == 2U, "40 MHz clock");
_Static_assert(STUDIO_RADIO_BRR == 347U, "40 MHz USART2 baud divider");
#endif
_Static_assert(STUDIO_HCLK_HZ / STUDIO_ADC_DIVIDER == 20000000U, "20 MHz ADC clock");
_Static_assert(STUDIO_HCLK_HZ / (STUDIO_TIM6_PRESCALER + 1U) / (STUDIO_TIM6_RELOAD + 1U) == 1000U,
               "1 kHz matrix scan");
_Static_assert(STUDIO_HCLK_HZ / (STUDIO_LED_PWM_PRESCALER + 1U) / (STUDIO_LED_PWM_RELOAD + 1U) == 1001U,
               "LED PWM frequency");

Registers rcc, lptim, iwdg, pwr, scb, systick, tim6, nvic, usart2, i2c1;
static uint32_t masked, ticks, sleeps, restores, scenario;
static bool ready, key, vbus, matrix_edge;
static unsigned settings[3];
TickType_t xTaskGetTickCount(void) { return ticks; }
bool tud_mounted(void) { return false; }
bool tud_suspended(void) { return false; }
bool studio_vbus_present(void) { return vbus; }
bool studio_matrix_wake_ready(void) { return ready; }
bool studio_matrix_any_pressed(void) { return key; }
bool studio_matrix_wake_pending(void) { return key || matrix_edge; }
uint16_t vial_settings_value(uint8_t id, uint16_t fallback) {
    if (id == STUDIO_POWER_SAVING_SETTING) return settings[0];
    if (id == STUDIO_SLEEP_MINUTES_SETTING) return settings[1];
    if (id == STUDIO_MATRIX_WAKE_SETTING) return settings[2];
    return fallback;
}
void studio_led_set(uint8_t mask, uint8_t color) { (void)mask; (void)color; }
uint32_t __get_PRIMASK(void) { return masked; }
void __disable_irq(void) { masked=1; }
void __set_PRIMASK(uint32_t value) {
    if (sleeps) {
        assert(restores == sleeps); // clocks restored before any ISR can run
        assert(!NVIC_GetEnableIRQ(LPTIM1_IRQn));
        assert(!(nvic.ISPR[LPTIM1_IRQn/32] & (1UL<<(LPTIM1_IRQn%32))));
        assert(systick.CTRL == 7 && tim6.CR1 == TIM_CR1_CEN);
        assert(NVIC_GetEnableIRQ(TIM6_DAC_IRQn));
        assert(!(scb.SCR & SCB_SCR_SLEEPDEEP_Msk));
    }
    masked=value;
}
void NVIC_SetPriority(unsigned irq, unsigned priority) { assert(irq==LPTIM1_IRQn && priority==6); }
void studio_power_restore_clocks(void) {
    assert(masked && !(scb.SCR & SCB_SCR_SLEEPDEEP_Msk));
    assert(systick.CTRL == 0 && !(tim6.CR1 & TIM_CR1_CEN));
    ++restores;
}
void __WFI(void) {
#ifndef STUDIO_DEEP_SLEEP
    assert(!masked && !(scb.SCR & SCB_SCR_SLEEPDEEP_Msk));
    ++sleeps;
#else
    assert(masked && systick.CTRL==0 && !(tim6.CR1 & TIM_CR1_CEN));
    assert(!NVIC_GetEnableIRQ(TIM6_DAC_IRQn));
    assert(scb.SCR & SCB_SCR_SLEEPDEEP_Msk);
    // A leftover timer pending bit would cause WFI to return immediately.
    assert(!(nvic.ISPR[LPTIM1_IRQn/32] & (1UL<<(LPTIM1_IRQn%32))));
    ++sleeps;
    assert(sleeps<=250);
    NVIC_SetPendingIRQ(LPTIM1_IRQn);
    if (sleeps==2) {
        if (scenario==0) key=true; // TIM6-only column: no EXTI event
        if (scenario==3) matrix_edge=true;
        if (scenario==1) NVIC_SetPendingIRQ(40); // peripheral event must be preserved
    }
#endif
}
static void reset(void) {
    rcc=(Registers){.CSR=RCC_CSR_LSIRDY};
    lptim=(Registers){.ISR=LPTIM_ISR_ARROK};
    iwdg=pwr=scb=systick=tim6=nvic=(Registers){0};
    systick.CTRL=7; tim6.CR1=TIM_CR1_CEN;
    usart2=(Registers){.ISR=USART_ISR_TC}; i2c1=(Registers){0};
    NVIC_EnableIRQ(TIM6_DAC_IRQn); NVIC_EnableIRQ(40);
    masked=sleeps=restores=scenario=0; ticks=60000; s_last_activity=0;
    ready=true; key=vbus=matrix_edge=false;
    s_radio_asleep=true; s_manual_sleep=false; s_stop_entries=0; s_wake_reason=0;
    settings[0]=settings[1]=settings[2]=1;
}
int main(void) {
#ifndef STUDIO_DEEP_SLEEP
    reset(); studio_power_request_sleep();
    assert(!studio_power_sleep_requested());
    studio_power_radio_asleep(true); studio_power_idle();
    assert(sleeps==1 && restores==0);
#else
    reset(); assert(studio_power_sleep_requested());
    settings[0]=0; assert(!studio_power_sleep_requested()); settings[0]=1;
    settings[1]=0; assert(!studio_power_sleep_requested()); settings[1]=1;
    settings[2]=0; assert(!studio_power_sleep_requested()); settings[2]=1;
    s_radio_asleep=false; enter_stop(); assert(!sleeps); s_radio_asleep=true;
    ready=false; enter_stop(); assert(!sleeps && !masked);
    reset(); key=true; enter_stop(); assert(!sleeps && !masked);
    reset(); vbus=true; enter_stop(); assert(!sleeps && !masked);
    reset(); rcc.APB1ENR1=RCC_APB1ENR1_USBFSEN; enter_stop(); assert(!sleeps);
    reset(); usart2.ISR=0; enter_stop(); assert(!sleeps);
    reset(); i2c1.ISR=I2C_ISR_BUSY; enter_stop(); assert(!sleeps);
    reset(); scb.ICSR=SCB_ICSR_PENDSVSET_Msk; enter_stop(); assert(!sleeps);
    reset(); enter_stop(); assert(sleeps==2 && !masked && !studio_power_sleep_requested());
    assert(nvic.ISPR[TIM6_DAC_IRQn/32] & (1UL<<(TIM6_DAC_IRQn%32)));
    reset(); scenario=1; enter_stop(); assert(sleeps==2 && !masked);
    assert(nvic.ISPR[40/32] & (1UL<<(40%32)));
    assert(s_radio_asleep && studio_power_sleep_requested() && s_wake_reason==3);
    reset(); scenario=3; enter_stop(); assert(sleeps==2 && !s_radio_asleep && s_wake_reason==1);
    reset(); ticks=0; assert(!studio_power_sleep_requested());
    studio_power_request_sleep(); assert(studio_power_sleep_requested());
    studio_power_activity(); assert(!studio_power_sleep_requested());
#ifdef STUDIO_SLEEP_DIAGNOSTICS
    reset(); scenario=2; enter_stop(); assert(sleeps==250 && !masked);
    assert(studio_power_probe_count==250 && studio_power_stop_stage==5);
#endif
#endif
}
