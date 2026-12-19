#include "hal_gpio.h"
#include "dmk_platform_usb.h"
#include "studio_boot_hid.h"
#include "studio_clock.h"
#include "studio_dip.h"
#include "studio_power.h"
#include "tusb.h"
#include "usb.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

extern void studio_storage_erase_early(void);

#define STUDIO_APP_BASE 0x08008400UL
#define WATCHDOG_OWNER (*(volatile uint32_t *)0x2000FFF0UL)
#define WATCHDOG_COOKIE 0x53545744UL
#define STUDIO_BOOT_MARKER (*(volatile uint32_t *)0x2000FFF8UL)
#define STUDIO_BOOT_MODE (*(volatile uint32_t *)0x2000FFFCUL)

// Recovery fallback: if VBUS is present but the device never enumerates within
// this window, jump to the PFU bootloader so the image can be replaced. Battery
// / Bluetooth operation (no VBUS) is never forced into recovery.
#ifndef STUDIO_USB_ENUM_TIMEOUT_MS
#define STUDIO_USB_ENUM_TIMEOUT_MS 20000
#endif

// Paranoid Mode (DIP 1 / SW1, column 0 = PC15) is latched once at boot and
// switches the USB configuration to a keyboard-only descriptor, matching the
// HHKB Classic's SW1 behavior (no VIA/VIAL/raw-HID/boot interfaces).
static bool s_paranoid_mode;

bool keyboard_paranoid_mode(void) {
    return s_paranoid_mode;
}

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

void studio_dip_scan(uint16_t *mask) {
    static const pin_t cols[15] = {
        STUDIO_PIN_C(15), STUDIO_PIN_C(14), STUDIO_PIN_C(2), STUDIO_PIN_C(12), STUDIO_PIN_C(11),
        STUDIO_PIN_C(10), STUDIO_PIN_C(9), STUDIO_PIN_C(8), STUDIO_PIN_C(7), STUDIO_PIN_C(6),
        STUDIO_PIN_C(0), STUDIO_PIN_C(4), STUDIO_PIN_C(3), STUDIO_PIN_C(1), STUDIO_PIN_C(13),
    };
    const pin_t row = STUDIO_PIN_A(15); // stock row 6
    for (unsigned i = 0; i < 15; ++i) {
        hal_gpio_init(cols[i]);
        hal_gpio_pull_up(cols[i]);
    }
    hal_gpio_init(row);
    hal_gpio_set_dir(row, true);
    hal_gpio_put(row, false);
    hal_sleep_us(100);
    uint16_t bits = 0;
    for (unsigned i = 0; i < 15; ++i) {
        if (!hal_gpio_get(cols[i]))
            bits |= (uint16_t)(1U << i);
    }
    hal_gpio_put(row, true);
    *mask = bits;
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
    const uint32_t latency = STUDIO_FLASH_WAIT_STATES << FLASH_ACR_LATENCY_Pos;
    FLASH->ACR = latency | FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != latency) {
    }

    // HSI16 / 1 × 10 / 2 gives 80 MHz at PLLR.
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | (10UL << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLREN;
    const uint32_t ahb = STUDIO_AHB_DIVIDER == 1U ? RCC_CFGR_HPRE_DIV1 : RCC_CFGR_HPRE_DIV2;
    RCC->CFGR = ahb | RCC_CFGR_SW_HSI;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
    }
    RCC->CFGR = ahb | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }
}

#ifdef STUDIO_DEEP_SLEEP
void studio_power_restore_clocks(void) {
    // STOP2 disables the PLL. Restore the configured HCLK/PCLK before any UART,
    // timer or FreeRTOS interrupt can run. USB is already off before entry;
    // its owner task brings it back on VBUS attach.
    clock_init();
}
#endif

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

    // DIP switches are matrix-wired on stock row 6 (PA15), which is not part
    // of the DMK matrix, so they are sampled explicitly here on one row drive.
    // DIP 6 (column 5 = PC10) requests the PFU bootloader as a fallback when
    // Esc cannot be used (Classic SW6 convention). DIP 1 (column 0 = PC15)
    // enables Paranoid Mode (Classic SW1 convention). DIP 5 + DIP 6 erases the
    // DMK-owned settings flash before entering the bootloader, leaving the
    // stock external EEPROM (0x54) untouched. All are active-low.
    const pin_t dip_row = STUDIO_PIN_A(15);
    const pin_t dip_recovery_col = STUDIO_PIN_C(10); // column 5 = DIP 6
    const pin_t dip_paranoid_col = STUDIO_PIN_C(15); // column 0 = DIP 1
    const pin_t dip_erase_col = STUDIO_PIN_C(11);    // column 4 = DIP 5
    hal_gpio_init(dip_recovery_col);
    hal_gpio_pull_up(dip_recovery_col);
    hal_gpio_init(dip_paranoid_col);
    hal_gpio_pull_up(dip_paranoid_col);
    hal_gpio_init(dip_erase_col);
    hal_gpio_pull_up(dip_erase_col);
    hal_gpio_init(dip_row);
    hal_gpio_set_dir(dip_row, true);
    hal_gpio_put(dip_row, false);
    hal_sleep_us(100);
    s_paranoid_mode = !hal_gpio_get(dip_paranoid_col);
    const bool dip_recovery = !hal_gpio_get(dip_recovery_col);
    const bool dip_erase = !hal_gpio_get(dip_erase_col);
    hal_gpio_put(dip_row, true);
    if (dip_recovery) {
        if (dip_erase)
            studio_storage_erase_early();
        platform_bootloader_jump();
    }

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

static bool usb_ever_mounted;

void platform_idle_hook(void) {
    IWDG->KR = 0xAAAA;

    if (tud_mounted()) {
        usb_ever_mounted = true;
    } else if (!usb_ever_mounted && studio_vbus_present() &&
               xTaskGetTickCount() >= pdMS_TO_TICKS(STUDIO_USB_ENUM_TIMEOUT_MS)) {
        platform_bootloader_jump();
    }
    studio_power_idle();
}

// Vendor HID report descriptor (usage page 0xFF60 / usage 0x0061, 32-byte
// in/out), recovered verbatim from stock B009 MAIN.
const uint8_t studio_boot_report[34] = {
    // Usage page 0xFF63 (not 0xFF60) so this vendor channel does not collide
    // with the VIAL/VIA Raw HID interface, which owns 0xFF60/0x61.
    0x06, 0x63, 0xFF, 0x09, 0x61, 0xA1, 0x01,
    0x09, 0x62, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x95, 0x20, 0x75, 0x08, 0x81, 0x02,
    0x09, 0x63, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x95, 0x20, 0x75, 0x08, 0x91, 0x02,
    0xC0,
};

// Identity fields reported to the official PFU keymap tool. The firmware
// version is deliberately below every stock release so the tool offers stock as
// an update, giving a one-click restore path back to factory firmware.
static const uint8_t DMK_PRODUCT[12] = "HHKB-Studio";
static const uint8_t DMK_MODEL[10] = "PD-ID100B";
static const uint8_t DMK_SERIAL[11] = "A000000000";
static const uint8_t DMK_LAYOUT[3] = "US";
static const uint8_t DMK_BOOT_VERSION[4] = {0x41, 0x30, 0x30, 0x31}; /* "A001" */
static const uint8_t DMK_APP_VERSION[4] = {0x42, 0x30, 0x30, 0x38};  /* "B008" */

static uint8_t s_tx[32];
static volatile uint8_t s_tx_pending;
static uint8_t s_itf;

static void reply_get(uint16_t code) {
    memset(s_tx, 0, sizeof s_tx);
    s_tx[0] = 0x02;
    s_tx[1] = (uint8_t)(code >> 8);
    s_tx[2] = (uint8_t)(code & 0xFF);
    switch (code) {
    case 0x1001: /* product name */
        memcpy(s_tx + 3, DMK_PRODUCT, sizeof DMK_PRODUCT);
        break;
    case 0x1005: /* model name */
        memcpy(s_tx + 3, DMK_MODEL, sizeof DMK_MODEL);
        break;
    case 0x1007: /* serial number */
        memcpy(s_tx + 3, DMK_SERIAL, sizeof DMK_SERIAL);
        break;
    case 0x1002: /* keyboard layout */
        memcpy(s_tx + 3, DMK_LAYOUT, sizeof DMK_LAYOUT);
        break;
    case 0x1003: /* bootloader version */
        memcpy(s_tx + 3, DMK_BOOT_VERSION, sizeof DMK_BOOT_VERSION);
        break;
    case 0x100B: /* firmware version */
        memcpy(s_tx + 3, DMK_APP_VERSION, sizeof DMK_APP_VERSION);
        break;
    default:
        break;
    }
    s_tx_pending = 1;
}

static void reply_empty(uint8_t cmd) {
    memset(s_tx, 0, sizeof s_tx);
    s_tx[0] = cmd;
    s_tx_pending = 1;
}

void studio_boot_request(uint8_t instance, const uint8_t *report, uint16_t length) {
    s_itf = instance;
    if (length < 2)
        return;
    switch (report[0]) {
    case 0x0B: /* enter PFU boot mode — reset immediately, no ack needed */
        if (report[1] == 0x02)
            platform_bootloader_jump();
        break;
    case 0x02: /* get identity */
        if (length >= 3 && !s_tx_pending)
            reply_get((uint16_t)((report[1] << 8) | report[2]));
        break;
    case 0x03: /* set */
    case 0x12: /* read data */
    case 0x13: /* write data */
    default:
        /* Refuse keymap/settings access; DMK owns its keymap storage. */
        if (!s_tx_pending)
            reply_empty(report[0]);
        break;
    }
}

void studio_boot_task(void) {
    if (s_tx_pending && tud_mounted() && tud_hid_n_ready(s_itf) &&
        tud_hid_n_report(s_itf, 0, s_tx, sizeof s_tx))
        s_tx_pending = 0;
}
