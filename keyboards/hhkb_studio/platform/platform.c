#include "hal_gpio.h"
#include "dmk_platform_usb.h"
#include "studio_boot_hid.h"
#include "tusb.h"

#define STUDIO_APP_BASE 0x08008400UL
#define WATCHDOG_OWNER (*(volatile uint32_t *)0x2000FFF0UL)
#define WATCHDOG_COOKIE 0x53545744UL
#define STUDIO_BOOT_MARKER (*(volatile uint32_t *)0x2000FFF8UL)
#define STUDIO_BOOT_MODE (*(volatile uint32_t *)0x2000FFFCUL)

static void watchdog_start(void) {
    const uint32_t reset_flags = RCC->CSR;
    const bool watchdog_owned = WATCHDOG_OWNER == WATCHDOG_COOKIE;
    RCC->CSR |= RCC_CSR_RMVF;
    if ((reset_flags & RCC_CSR_IWDGRSTF) && watchdog_owned)
        platform_bootloader_jump();

    WATCHDOG_OWNER = WATCHDOG_COOKIE;
    IWDG->KR = 0xCCCC;
    IWDG->KR = 0x5555;
    IWDG->PR = IWDG_PR_PR_2; // LSI / 64
    IWDG->RLR = 3999;        // approximately 8 seconds at 32 kHz
    while (IWDG->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) {
    }
    IWDG->KR = 0xAAAA;
}

void SystemInit(void) {
    __disable_irq();
    SCB->VTOR = STUDIO_APP_BASE;
    SCB->CPACR |= 0xFUL << 20;
    SysTick->CTRL = 0;
    for (unsigned i = 0; i < 3; ++i) {
        NVIC->ICER[i] = UINT32_MAX;
        NVIC->ICPR[i] = UINT32_MAX;
    }
    __DSB();
    __ISB();
    watchdog_start();
}

void platform_bootloader_jump(void) {
    __disable_irq();
    WATCHDOG_OWNER = 0;
    STUDIO_BOOT_MARKER = 0xAEDEAEDE;
    STUDIO_BOOT_MODE = 0x0D15EA5E;
    NVIC_SystemReset();
}

void platform_system_reset(void) {
    __disable_irq();
    WATCHDOG_OWNER = 0;
    STUDIO_BOOT_MARKER = 0;
    STUDIO_BOOT_MODE = 0;
    NVIC_SystemReset();
}

void HardFault_Handler(void) {
    platform_bootloader_jump();
}

static void clock_init(void) {
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {
    }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {
    }
    RCC->CR &= ~RCC_CR_PLLON;
    while (RCC->CR & RCC_CR_PLLRDY) {
    }
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void)RCC->APB1ENR1;
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | PWR_CR1_VOS_0;
    while (PWR->SR2 & PWR_SR2_VOSF) {
    }
    FLASH->ACR = FLASH_ACR_LATENCY_2WS | FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_2WS) {
    }
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | (10UL << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLREN;
    RCC->CFGR = RCC_CFGR_HPRE_DIV2 | RCC_CFGR_SW_HSI;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
    }
    RCC->CFGR = RCC_CFGR_HPRE_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }
}

void platform_init(void) {
    clock_init();

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;

    // A held Esc can request the updater even when USB fails to enumerate.
    const pin_t esc_row = STUDIO_PIN_B(15);
    const pin_t esc_col = STUDIO_PIN_C(15);
    hal_gpio_init(esc_col);
    hal_gpio_pull_up(esc_col);
    hal_gpio_init(esc_row);
    hal_gpio_set_dir(esc_row, true);
    hal_gpio_put(esc_row, false);
    hal_sleep_us(100);
    const bool boot_requested = !hal_gpio_get(esc_col);
    hal_gpio_put(esc_row, true);
    if (boot_requested)
        platform_bootloader_jump();

    // PA11/PA12 are USB DM/DP (AF10) on the L433.
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFFUL << 12)) | (0xAAUL << 12);
    GPIOA->MODER = (GPIOA->MODER & ~(0xFUL << 22)) | (0xAUL << 22);
    GPIOA->PUPDR &= ~(0xFUL << 22);
    hal_gpio_init(STUDIO_PIN_C(5));
    dmk_usb_platform_enable();
    __enable_irq();
}

void dmk_usb_platform_enable(void) {
    PWR->CR2 |= PWR_CR2_USV;
    RCC->CCIPR &= ~RCC_CCIPR_CLK48SEL;
    RCC->CRRCR |= RCC_CRRCR_HSI48ON;
    while (!(RCC->CRRCR & RCC_CRRCR_HSI48RDY)) {
    }
    RCC->APB1ENR1 |= RCC_APB1ENR1_CRSEN | RCC_APB1ENR1_USBFSEN;
    (void)RCC->APB1ENR1;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_USBFSRST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_USBFSRST;
    CRS->CFGR = CRS_CFGR_SYNCSRC_1 | (34UL << CRS_CFGR_FELIM_Pos) | 47999UL;
    CRS->CR = (32UL << CRS_CR_TRIM_Pos) | CRS_CR_AUTOTRIMEN | CRS_CR_CEN;
    NVIC_SetPriority(USB_IRQn, 6);
}

void dmk_usb_platform_disable(void) {
    USB->BCDR &= ~USB_BCDR_DPPU;
    USB->CNTR = USB_CNTR_FRES | USB_CNTR_PDWN;
    RCC->APB1ENR1 &= ~(RCC_APB1ENR1_USBFSEN | RCC_APB1ENR1_CRSEN);
    RCC->CRRCR &= ~RCC_CRRCR_HSI48ON;
    PWR->CR2 &= ~PWR_CR2_USV;
}

void USB_IRQHandler(void) {
    tud_int_handler(0);
}

void platform_idle_hook(void) {
    IWDG->KR = 0xAAAA;
    __WFI();
}

const uint8_t studio_boot_report[25] = {
    0x06, 0x60, 0xFF, // Vendor usage page 0xFF60
    0x09, 0x61, 0xA1, 0x01,
    0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x20,
    0x09, 0x62, 0x81, 0x02,
    0x09, 0x63, 0x91, 0x02, 0xC0,
};

void studio_boot_request(uint8_t instance, const uint8_t *report, uint16_t length) {
    (void)instance;
    if (length == 32 && report[0] == 0x0B && report[1] == 2)
        platform_bootloader_jump();
}
