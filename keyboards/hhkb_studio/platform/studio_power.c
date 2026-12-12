#include "studio_power.h"

#include "studio_led.h"
#include "studio_radio.h"

#include "FreeRTOS.h"
#include "hooks.h"
#include "task.h"
#include "tusb.h"
#include "vial.h"

#include "stm32l4xx.h"

static volatile TickType_t s_last_activity;
static bool s_was_suspended;
static volatile bool s_radio_asleep;
static volatile bool s_manual_sleep;
static volatile uint16_t s_stop_entries;
static volatile uint8_t s_wake_reason;

extern bool studio_matrix_any_pressed(void);
extern bool studio_matrix_wake_ready(void);
extern bool studio_matrix_wake_pending(void);

bool studio_power_saving_enabled(void) {
    return vial_settings_value(STUDIO_POWER_SAVING_SETTING, 1) != 0;
}

// Note: do NOT override keyboard_power_saving_enabled() here. The core's
// matrix_scan_paused() treats "power saving enabled + no USB" as "pause the
// matrix", which would stop the Studio scanning keys on battery/Bluetooth.
// The Studio's own power saving reads studio_power_saving_enabled() directly.

uint8_t studio_power_sleep_minutes(void) {
    return (uint8_t)vial_settings_value(STUDIO_SLEEP_MINUTES_SETTING, 30);
}

bool studio_power_matrix_wake(void) {
    return vial_settings_value(STUDIO_MATRIX_WAKE_SETTING, 1) != 0;
}

void studio_power_activity(void) {
    s_last_activity = xTaskGetTickCount();
    s_manual_sleep = false;
    s_radio_asleep = false;
}

void studio_power_request_sleep(void) {
#ifdef STUDIO_DEEP_SLEEP
    s_manual_sleep = true;
#endif
}

void studio_power_radio_asleep(bool asleep) {
    s_radio_asleep = asleep;
}

void studio_power_diagnostics(uint8_t data[4]) {
    data[0] = s_radio_asleep;
    const uint16_t entries = s_stop_entries;
    data[1] = (uint8_t)entries;
    data[2] = (uint8_t)(entries >> 8);
    data[3] = s_wake_reason; // 1 key, 2 VBUS, 3 other IRQ, 4 bounded diagnostic.
}

bool studio_power_sleep_requested(void) {
#ifdef STUDIO_DEEP_SLEEP
    const uint8_t minutes = studio_power_sleep_minutes();
    if (!studio_power_saving_enabled() || !studio_power_matrix_wake() || studio_vbus_present())
        return false;
    // Held keys and a matrix scan/debounce in progress must not lose their link.
    if (!studio_matrix_wake_ready() || studio_matrix_any_pressed())
        return false;
    return s_manual_sleep || (minutes && (TickType_t)(xTaskGetTickCount() - s_last_activity) >=
           pdMS_TO_TICKS((uint32_t)minutes * 60000U));
#else
    return false;
#endif
}

void studio_power_tick(void) {
    const bool suspended = tud_mounted() && tud_suspended();
    if (suspended != s_was_suspended) {
        s_was_suspended = suspended;
        if (suspended)
            studio_led_set(0, 0);
    }
}

// Any matrix key press is user activity and resets the idle timer.
static bool on_matrix_change(uint8_t row, uint8_t col, bool pressed) {
    (void)row;
    (void)col;
    if (pressed)
        studio_power_activity();
    return false;
}
DMK_HOOK_SUBSCRIBER(studio_power_hooks, .matrix_change = on_matrix_change);

#ifdef STUDIO_DEEP_SLEEP
// Probe the matrix for a wake key instead of relying only on the EXTI lines:
// the five columns on GPIOC0..4 are TIM6-sampled and never raise an EXTI, so
// the periodic LPTIM wake reads the actual key state to catch every column.
#ifdef STUDIO_SLEEP_DIAGNOSTICS
// Debugger-visible breadcrumbs; LEDs require no scheduler or peripheral bus.
volatile uint32_t studio_power_stop_stage;
volatile uint32_t studio_power_probe_count;
static void stop_marker(uint32_t stage, uint8_t led, uint8_t color) {
    studio_power_stop_stage = stage;
    studio_led_set(led, color);
}
#else
#define stop_marker(stage, led, color) ((void)0)
#endif

// A defensive handler is still required even though the polling loop consumes
// normal LPTIM events with PRIMASK set. Never leave this vector at Default_Handler.
void LPTIM1_IRQHandler(void) {
    LPTIM1->ICR = LPTIM_ICR_ARRMCF;
}

static bool other_irq_pending(void) {
    // Preserve all other peripheral events and resume to service them, rather
    // than spin forever on an enabled pending interrupt with PRIMASK set.
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t pending = NVIC->ISPR[i] & NVIC->ISER[i];
        if (i == (unsigned)LPTIM1_IRQn / 32U)
            pending &= ~(1UL << ((unsigned)LPTIM1_IRQn % 32U));
        if (pending)
            return true;
    }
    return (SCB->ICSR & (SCB_ICSR_PENDSTSET_Msk | SCB_ICSR_PENDSVSET_Msk)) != 0;
}
// LSI / 128 ~= 250 Hz; ARR+1 = 5 ticks: ~20 ms for TIM6-only columns.
#define LPTIM_ARR 4U

static void lptim_start(void) {
    RCC->CSR |= RCC_CSR_LSION;
    while (!(RCC->CSR & RCC_CSR_LSIRDY)) {
    }
    RCC->APB1ENR1 |= RCC_APB1ENR1_LPTIM1EN;
    (void)RCC->APB1ENR1;
    // LPTIM1 clock = LSI (32 kHz).
    RCC->CCIPR = (RCC->CCIPR & ~RCC_CCIPR_LPTIM1SEL) | RCC_CCIPR_LPTIM1SEL_0;
    LPTIM1->CR = 0;
    LPTIM1->CFGR = 7UL << LPTIM_CFGR_PRESC_Pos; // /128
    LPTIM1->IER = LPTIM_IER_ARRMIE;
    LPTIM1->CR = LPTIM_CR_ENABLE;
    LPTIM1->ICR = LPTIM_ICR_ARROKCF;
    LPTIM1->ARR = LPTIM_ARR;
    while (!(LPTIM1->ISR & LPTIM_ISR_ARROK)) {
    }
    LPTIM1->CR |= LPTIM_CR_CNTSTRT;
}

static void lptim_stop(void) {
    NVIC_DisableIRQ(LPTIM1_IRQn);
    LPTIM1->IER = 0;
    LPTIM1->CR = 0;
    LPTIM1->ICR = LPTIM_ICR_ARRMCF | LPTIM_ICR_ARROKCF;
    __DSB();
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);
}

static void enter_stop(void) {
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    // The idle hook is not proof that the matrix is parked or that USB has
    // finished detaching. Do not suspend an active scan / USB teardown.
    if (!s_radio_asleep || !studio_matrix_wake_ready() || studio_matrix_any_pressed() ||
        studio_vbus_present() || (RCC->APB1ENR1 & RCC_APB1ENR1_USBFSEN) ||
        !(USART2->ISR & USART_ISR_TC) || (I2C1->ISR & I2C_ISR_BUSY) ||
        (SCB->ICSR & (SCB_ICSR_PENDSTSET_Msk | SCB_ICSR_PENDSVSET_Msk))) {
        __set_PRIMASK(primask);
        return;
    }

    const uint32_t systick_ctrl = SysTick->CTRL;
    const uint32_t tim6_cr1 = TIM6->CR1;
    const uint32_t tim6_irq = NVIC_GetEnableIRQ(TIM6_DAC_IRQn);
    const uint32_t saved_pwr = PWR->CR1;
    const uint32_t saved_scr = SCB->SCR;
    SysTick->CTRL = 0;
    TIM6->CR1 &= ~TIM_CR1_CEN;
    NVIC_DisableIRQ(TIM6_DAC_IRQn);
    // TIM6 only polls key levels; no event is lost by dropping its old tick.
    TIM6->SR = 0;
    NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
    studio_led_set(0, 0);
    stop_marker(1, STUDIO_LED_1, STUDIO_LED_RED);
#ifdef STUDIO_SLEEP_DIAGNOSTICS
    studio_power_probe_count = 0;
#endif
    lptim_start();
    NVIC_SetPriority(LPTIM1_IRQn, 6);
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);
    NVIC_EnableIRQ(LPTIM1_IRQn);
    PWR->SCR = PWR_SCR_CWUF;
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_LPMS) | PWR_CR1_LPMS_STOP2;

    bool entered = false;
    bool diagnostic_timeout = false;
    for (;;) {
        IWDG->KR = 0xAAAA;
        if (studio_vbus_present() || studio_matrix_wake_pending() || other_irq_pending())
            break;
#ifdef STUDIO_SLEEP_DIAGNOSTICS
        // Bounded bring-up: return even without a key after ~5 seconds.
        // LSI is approximate; this is not a current-consumption test.
        if (studio_power_probe_count >= 250U) {
            diagnostic_timeout = true;
            break;
        }
        stop_marker(2, (studio_power_probe_count & 1U) ? STUDIO_LED_2 : STUDIO_LED_1,
                    STUDIO_LED_BLUE);
#endif
        LPTIM1->ICR = LPTIM_ICR_ARRMCF;
        __DSB();
        NVIC_ClearPendingIRQ(LPTIM1_IRQn);
        // Recheck after acknowledging the timer; preserve racing key/IRQ events.
        if (studio_vbus_present() || studio_matrix_wake_pending() || other_irq_pending())
            break;
        SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
        if (!entered) {
            ++s_stop_entries;
            entered = true;
        }
        __DSB();
        __WFI();
        __ISB();
        SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
        stop_marker(3, STUDIO_LED_3, STUDIO_LED_WHITE);
        studio_power_restore_clocks();
        stop_marker(4, STUDIO_LED_3, STUDIO_LED_GREEN);
#ifdef STUDIO_SLEEP_DIAGNOSTICS
        ++studio_power_probe_count;
#endif
    }

    // No LPTIM IRQ may escape into the scheduler. In particular, disabling the
    // peripheral alone does not clear an already pending NVIC exception.
    lptim_stop();
    PWR->CR1 = saved_pwr;
    SCB->SCR = saved_scr;
    PWR->SCR = PWR_SCR_CWUF;
    TIM6->CNT = 0;
    TIM6->CR1 = tim6_cr1;
    if (tim6_irq)
        NVIC_EnableIRQ(TIM6_DAC_IRQn);
    // Wake via the normal matrix ISR even for a TIM6-only column. Keep the
    // parked rows asserted; the matrix task owns disarming and rescanning.
    if (studio_matrix_any_pressed())
        NVIC_SetPendingIRQ(TIM6_DAC_IRQn);
    // A peripheral interrupt is not user activity: service it with the radio
    // still idle, then return to STOP. Only a key, USB or bounded test wakes BLE.
    const bool key_wake = studio_matrix_wake_pending();
    const bool usb_wake = studio_vbus_present();
    s_wake_reason = key_wake ? 1 : usb_wake ? 2 : diagnostic_timeout ? 4 : 3;
    if (key_wake || usb_wake || diagnostic_timeout)
        studio_power_activity();
    SysTick->CTRL = systick_ctrl;
    stop_marker(5, STUDIO_LED_4, STUDIO_LED_GREEN);
    __DSB();
    __ISB();
    __set_PRIMASK(primask);
}

#endif // STUDIO_DEEP_SLEEP

void studio_power_idle(void) {
#ifdef STUDIO_DEEP_SLEEP
    if (s_radio_asleep && studio_power_sleep_requested())
        enter_stop();
    else
        __WFI();
#else
    __WFI();
#endif
}
