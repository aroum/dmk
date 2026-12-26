#include "classic_matrix.h"
#include "analog_snapshot.h"
#ifdef DMK_ANALOG_MIDI
#include "analog_midi_runtime.h"
#endif
#include "ec_curve.h"
#include "deep_repeat.h"
#include "ec_settings.h"
#include "layers.h"
#include "rapid_trigger.h"
#include "scan_cache.h"
#ifdef HHKB_HYBRID
#include "hybrid.h"
#endif
#include "FreeRTOS.h"
#include "stm32l0xx.h"
#include "stm32l0xx_ll_adc.h"
#include "task.h"

#if defined(HHKB_JIS) && HHKB_SCAN_JIS_PACKED
#define HHKB_SCAN_OPT_LEVEL "Os"
#else
#define HHKB_SCAN_OPT_LEVEL "O2"
#endif

#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
volatile uint32_t hhkb_scan_phase_sample;
#endif

#if HHKB_SCAN_SLOT_PROFILE
volatile uint32_t hhkb_slot_times;
volatile uint16_t hhkb_slot_pulse;
#endif

static inline void delay_us_nop(uint32_t us) {
    for (volatile uint32_t i = 0; i < us * 6; i++) {
        __NOP();
    }
}

static inline void scan_wait_since(uint16_t start, uint16_t us) {
    uint16_t ticks = us * HHKB_SCAN_TIMER_TICKS_PER_US;
    while ((uint16_t)(TIM2->CNT - start) < ticks) {
    }
}
static inline void scan_delay_us(uint16_t us) {
    scan_wait_since((uint16_t)TIM2->CNT, us);
}

static bool s_oversampling_applied = false;

static inline bool adc_prepare_sample(void) {
    uint32_t timeout = 5000;
    while ((ADC1->CR & ADC_CR_ADSTP) && --timeout)
        ;
    if (!timeout)
        return false;
    return true;
}

static inline uint16_t adc_finish_sample(void) {
    uint32_t timeout = 5000;
    while (!(ADC1->ISR & ADC_ISR_EOC) && --timeout)
        ;
    if (!timeout)
        return UINT16_MAX;
    return (uint16_t)(ADC1->DR & 0x0FFF);
}

static hhkb_scan_cache_t s_scan_cache;
static uint16_t repeat_press, repeat_release;
static bool repeat_at_bottom;
// Reused by the single matrix task; no extra stack pressure.
static uint16_t s_cal_samples[MATRIX_COLS][MATRIX_ROWS];
typedef struct {
    uint16_t raw, travel;
    uint8_t col, row;
    bool valid, pressed;
} scan_pending_t;

// Keep repeat processing out of the SRAM acquisition loop.
static __attribute__((noinline)) void scan_repeat_depth(const scan_pending_t *pending, const rt_key_t *key,
                                                        const rt_scan_cfg_t *scan) {
    uint16_t travel = repeat_press && pending->pressed && pending->raw != UINT16_MAX
                          ? rt_scan_normalize(key, pending->raw, scan)
                          : 0;
    uint8_t depth = 0;
    if (travel) {
        bool deep = travel >= repeat_press;
        if (repeat_at_bottom) {
            // Fixed-point travel can round down at the calibrated peak.
            uint16_t peak = s_cal_peak[pending->col][pending->row];
            if (peak < key->base + RT_MIN_RANGE)
                peak = key->base + RT_DEFAULT_RANGE;
            deep = pending->raw >= peak;
        }
        depth = deep ? 2 : travel >= repeat_release;
    }
    hhkb_repeat_depth[pending->row][pending->col] = depth;
}

// Normalize once while C57 discharges, with IRQs enabled.
static inline __attribute__((always_inline)) void scan_prepare_pending(scan_pending_t *pending,
                                                                       const rt_scan_cfg_t *scan, bool debug) {
    if (pending->valid && pending->raw != UINT16_MAX && debug)
        pending->travel = rt_scan_normalize(&s_rt_keys[pending->col][pending->row], pending->raw, scan);
}

// Pure RAM work: process the preceding key while C57 discharges.
// Logging and calibration callbacks must stay outside the acquisition IRQ mask.
static inline __attribute__((always_inline)) bool
scan_process_pending(scan_pending_t *pending, const rt_scan_cfg_t *scan, bool cache_all_valid, matrix_row_t matrix[]) {
    if (__builtin_expect(!pending->valid, 0))
        return false;
    rt_key_t *key = &s_rt_keys[pending->col][pending->row];
    matrix_row_t previous = matrix[pending->row];
    matrix_row_t bit = (matrix_row_t)(1U << pending->col);
    if (__builtin_expect(pending->raw == UINT16_MAX, 0)) {
        pending->pressed = key->down;
    } else if (__builtin_expect(
                   !cache_all_valid && !hhkb_scan_cache_entry_valid(&s_scan_cache, pending->col, pending->row), 0)) {
        // This cell's thresholds are not rebuilt for the current cfg yet: take
        // the uncached reference path, which the cache reproduces bit-for-bit.
        // Classic mode must keep last_raw current for the ext restore on a
        // later RT enable; the cached RT path never writes the cache, so the
        // RT fallback does not either.
        uint16_t travel;
        pending->pressed = rt_update_scan_sample(key, scan, pending->raw, &travel);
        if (!scan->cfg.rt_enabled)
            s_scan_cache.key[pending->col][pending->row].last_raw = pending->raw;
    } else if (!scan->cfg.rt_enabled) {
        rt_raw_cache_t *cache = &s_scan_cache.key[pending->col][pending->row];
        if (__builtin_expect(pending->raw < cache->press_raw && !key->down && !key->latched && !(previous & bit), 1)) {
            // Preserve the sample used to seed the RT anchor when RT is enabled.
            cache->last_raw = pending->raw;
            pending->pressed = false;
            return false;
        }
        pending->pressed = rt_update_raw_cached(key, cache, pending->raw);
    } else {
        pending->pressed =
            rt_update_scan_cached(key, &s_scan_cache.key[pending->col][pending->row], scan, pending->raw, NULL);
    }
    if (pending->pressed || (previous & bit))
        scan_repeat_depth(pending, key, scan);
    if (__builtin_expect(pending->pressed, 0)) {
        if (!(previous & bit)) {
            matrix[pending->row] = previous | bit;
            return true;
        }
    } else if (__builtin_expect((previous & bit) != 0, 0)) {
        matrix[pending->row] = previous & (matrix_row_t)~bit;
        return true;
    }
    return false;
}

static inline __attribute__((always_inline)) void
scan_report_pending(const scan_pending_t *pending, bool capture, bool calibrating, bool debug, bool *capture_failed) {
    if (!pending->valid)
        return;
    if (pending->raw == UINT16_MAX) {
        if (capture)
            *capture_failed = true;
        return;
    }
    if (calibrating) {
        if (capture)
            hhkb_cal_accumulate_baseline(pending->col, pending->row, pending->raw);
        else
            hhkb_cal_record_peak(pending->col, pending->row, pending->raw);
    }
    if (__builtin_expect(debug, 0))
        hhkb_debug_feed_sample(pending->col, pending->row, pending->raw, pending->travel, pending->pressed);
}

#if HHKB_SCAN_MODE_SPLIT
// Share sample processing between the two RAM loops to limit code growth.
static __attribute__((noinline, section(".RamFunc"), optimize("Os"))) bool
scan_finish_pending(scan_pending_t *pending, const rt_scan_cfg_t *prepared, bool cache_all_valid,
                    matrix_row_t current_matrix[], bool debug_topre, bool *capture_failed) {
    if (__builtin_expect(debug_topre, 0))
        scan_prepare_pending(pending, prepared, true);
    bool changed = scan_process_pending(pending, prepared, cache_all_valid, current_matrix);
    if (__builtin_expect(debug_topre, 0))
        scan_report_pending(pending, false, false, true, capture_failed);
    return changed;
}
#endif

void hhkb_matrix_hardware_init(void) {
    // Enable GPIO clocks
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN | RCC_IOPENR_GPIOCEN | RCC_IOPENR_GPIODEN;

    // Row drive pins (B0, B1, B2, B10) & Demux pins (B12, B13, B14, B15) as Push-Pull Output
    GPIOB->MODER &= ~((3U << (0 * 2)) | (3U << (1 * 2)) | (3U << (2 * 2)) | (3U << (10 * 2)) |
                      ((HHKB_ROW_MASK & 0x800U) ? (3U << 22) : 0U) | (3U << (12 * 2)) | (3U << (13 * 2)) |
                      (3U << (14 * 2)) | (3U << (15 * 2)));
    GPIOB->MODER |= ((1U << (0 * 2)) | (1U << (1 * 2)) | (1U << (2 * 2)) | (1U << (10 * 2)) |
                     ((HHKB_ROW_MASK & 0x800U) ? (1U << 22) : 0U) | (1U << (12 * 2)) | (1U << (13 * 2)) |
                     (1U << (14 * 2)) | (1U << (15 * 2)));
    GPIOB->OSPEEDR |= ((3U << (0 * 2)) | (3U << (1 * 2)) | (3U << (2 * 2)) | (3U << (10 * 2)) |
                       ((HHKB_ROW_MASK & 0x800U) ? (3U << 22) : 0U) | (3U << (12 * 2)) | (3U << (13 * 2)) |
                       (3U << (14 * 2)) | (3U << (15 * 2)));

    // Row drive pins idle HIGH (unselected)
    GPIOB->BSRR = HHKB_ROW_MASK;

    // Analog control: PC6, PC7, PC8 and sensor board power PC14 as Push-Pull Output
    GPIOC->MODER &= ~((3U << (6 * 2)) | (3U << (7 * 2)) | (3U << (8 * 2)) | (3U << (14 * 2)));
    GPIOC->MODER |= ((1U << (6 * 2)) | (1U << (7 * 2)) | (1U << (8 * 2)) | (1U << (14 * 2)));
    GPIOC->OSPEEDR |= ((3U << (6 * 2)) | (3U << (7 * 2)) | (3U << (8 * 2)) | (3U << (14 * 2)));
    GPIOC->BRR = (1U << 6) | (1U << 7) | (1U << 8);
    GPIOC->BSRR = (1U << 14); // Enable power for sensor board

    // ADC input: PA1 (IN1) as Analog
    GPIOA->MODER |= (3U << (1 * 2));

    // Enable ADC clock
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    RCC->APB2RSTR |= RCC_APB2RSTR_ADC1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_ADC1RST;

    ADC1->CR |= ADC_CR_ADVREGEN;
    delay_us_nop(2000); // Restore conservative ADC regulator startup delay

    // Calibrate ADC
    ADC1->CR |= ADC_CR_ADCAL;
    uint32_t cal_timeout = 100000;
    while ((ADC1->CR & ADC_CR_ADCAL) && --cal_timeout)
        ;

    ADC1->CFGR1 = 0;
    ADC1->CFGR2 = LL_ADC_CLOCK_SYNC_PCLK_DIV2;
    ADC1->CHSELR = ADC_CHSELR_CHSEL1;
    ADC1->SMPR = 0; // 1.5 ADC clock cycles

    // Enable ADC
    ADC1->ISR = ADC_ISR_ADRDY;
    ADC1->CR |= ADC_CR_ADEN;
    uint32_t rdy_timeout = 100000;
    while (!(ADC1->ISR & ADC_ISR_ADRDY) && --rdy_timeout)
        ;

    // Initialize calibration, thresholds and rapid-trigger state before scanning.
    hhkb_calibration_load();
    ec_curve_rebuild();
}

// Keep peripheral power sequencing out of the scarce scanner SRAM section.
__attribute__((noinline)) static void scan_adc_prepare(bool adc_autoff) {
    bool requested = hhkb_get_oversampling();
#ifdef HHKB_HYBRID
    if (hhkb_hybrid_on_battery())
        requested = hhkb_bt_oversampling();
#endif
    bool oversampling = requested && hhkb_get_effective_scan_rate() != 4;
    if (oversampling != s_oversampling_applied) {
        while (ADC1->CR & ADC_CR_ADSTART)
            ;
        ADC1->CR |= ADC_CR_ADDIS;
        while (ADC1->CR & ADC_CR_ADEN)
            ;
        if (oversampling)
            ADC1->CFGR2 |= ADC_CFGR2_OVSE | LL_ADC_OVS_RATIO_4 | LL_ADC_OVS_SHIFT_RIGHT_2;
        else
            ADC1->CFGR2 &= ~ADC_CFGR2_OVSE;
        if (!adc_autoff) {
            ADC1->ISR = ADC_ISR_ADRDY;
            ADC1->CR |= ADC_CR_ADEN;
            while (!(ADC1->ISR & ADC_ISR_ADRDY)) {
            }
        }
        s_oversampling_applied = oversampling;
    }

    if (!adc_autoff && !(ADC1->CR & ADC_CR_ADEN)) {
        while (ADC1->CR & ADC_CR_ADDIS) {
        }
        ADC1->ISR = ADC_ISR_ADRDY;
        ADC1->CR |= ADC_CR_ADEN;
        while (!(ADC1->ISR & ADC_ISR_ADRDY)) {
        }
    }
}

__attribute__((noinline)) static void scan_adc_idle(void) {
#ifdef HHKB_HYBRID
    if (hhkb_hybrid_on_battery()) {
        while (ADC1->CR & ADC_CR_ADSTART) {
        }
        ADC1->CR |= ADC_CR_ADDIS;
        while (ADC1->CR & ADC_CR_ADEN) {
        }
    }
#endif
}

#ifdef DMK_ANALOG_MIDI
// Process depth after acquisition, with interrupts enabled.
static void publish_midi_depth(const rt_scan_cfg_t *scan) {
    uint32_t tick = xTaskGetTickCount();
    for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
        for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
            int16_t index = keyboard_get_flat_key_index(row, col);
            uint16_t raw = s_cal_samples[col][row];
            if (index < 0 || raw == UINT16_MAX)
                continue;
            uint16_t depth = rt_scan_normalize(&s_rt_keys[col][row], raw, scan);
            analog_midi_sample((uint8_t)index, depth, tick);
        }
    }
    analog_midi_end_scan();
}
#endif

// Only a requested diagnostic snapshot uses this Flash-resident conversion pass.
__attribute__((noinline)) static void publish_scan_snapshot(const rt_scan_cfg_t *prepared) {
    for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
        for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
            uint16_t raw = s_cal_samples[col][row];
            const rt_key_t *key = &s_rt_keys[col][row];
            uint16_t travel = raw == UINT16_MAX ? 0 : rt_scan_normalize(key, raw, prepared);
            analog_snapshot_data[row * MATRIX_COLS + col] = analog_snapshot_value(travel, key->down);
        }
    }
    analog_snapshot_publish();
}

// Keep both acquisition modes in SRAM so EEPROM writes cannot stall the scanner.
// Match the scanner optimization level before inlining to avoid spilling the JIS row counter.
static inline __attribute__((always_inline, optimize(HHKB_SCAN_OPT_LEVEL))) bool
scan_acquire_matrix(matrix_row_t current_matrix[], scan_pending_t *pending, const rt_scan_cfg_t *prepared,
                    bool cache_all_valid, bool debug_topre, bool buffer_samples, bool *capture_failed,
                    bool adc_autoff) {
#if HHKB_SCAN_SLOT_PROFILE || HHKB_SCAN_PHASE_PROFILE
    const bool profile_scan = hhkb_get_debug_flag(DEBUG_FLAG_RATE);
#endif
    bool changed = false;
    uint16_t row_settle_us = adc_autoff ? 25 : 2;
    static const uint16_t row_pins[MATRIX_ROWS] __attribute__((section(".RamFunc.scan_tables"))) = HHKB_ROW_BITS;

#if HHKB_SCAN_SLOT_PROFILE
    uint16_t probe_start = 0, probe_release = 0, probe_pulse = 0;
#endif
    for (uint8_t col = 0; col < MATRIX_COLS; col++) {
        if (col == 8) {
            GPIOC->BRR = (1U << 6);
            GPIOB->BSRR = (1U << 15);
        }

        // B12–B14 carry the low three column bits on both multiplexers.
        uint32_t mux_address = col & 7U;
        GPIOB->BSRR = (mux_address << 12) | ((mux_address ^ 7U) << 28);
        uint16_t settle_start = 0;
#if HHKB_SCAN_USB_FAST || HHKB_SCAN_MODE_SPLIT
        if (adc_autoff)
#endif
            settle_start = (uint16_t)TIM2->CNT;
#if HHKB_SCAN_EARLY_DISCHARGE
        bool early = false;
        uint16_t early_start = 0;
#endif

#if defined(HHKB_JIS) && HHKB_SCAN_JIS_PACKED
        // Three bits per row (row + 1), least significant slot first.
#define JIS_ROWS(a, b, c, d, e) ((a) | ((b) << 3) | ((c) << 6) | ((d) << 9) | ((e) << 12))
        static const uint16_t slots[MATRIX_COLS] __attribute__((section(".RamFunc.scan_tables"))) = {
            JIS_ROWS(1, 3, 4, 5, 0), JIS_ROWS(1, 2, 4, 5, 0), JIS_ROWS(1, 3, 4, 5, 0), JIS_ROWS(1, 2, 3, 4, 5),
            JIS_ROWS(1, 3, 4, 5, 0), JIS_ROWS(1, 3, 4, 5, 0), JIS_ROWS(1, 2, 3, 4, 5), JIS_ROWS(1, 3, 4, 5, 0),
            JIS_ROWS(1, 2, 3, 4, 5), JIS_ROWS(1, 2, 3, 4, 5), JIS_ROWS(1, 2, 3, 4, 5), JIS_ROWS(1, 2, 3, 4, 5),
            JIS_ROWS(1, 2, 3, 4, 5), JIS_ROWS(1, 2, 3, 4, 5), JIS_ROWS(1, 2, 3, 4, 5),
        };
#undef JIS_ROWS
        for (uint16_t slots_left = slots[col]; slots_left; slots_left >>= 3)
#else
#if defined(HHKB_JIS) && HHKB_SCAN_ROW_ORDER
        // Missing rows are R1 (mask 29) or R2 (mask 27). Preserve scan order.
        static const uint8_t skip[MATRIX_COLS]
            __attribute__((section(".RamFunc.scan_tables"))) = {1, 2, 1, 5, 1, 1, 5, 1, 5, 5, 5, 5, 5, 5, 5};
        uint8_t missing = skip[col];
        uint8_t count = MATRIX_ROWS - (missing < MATRIX_ROWS);
#else
        const uint8_t count = MATRIX_ROWS;
#endif
        for (uint8_t i = 0; i < count; ++i)
#endif
        {
#if defined(HHKB_JIS) && HHKB_SCAN_JIS_PACKED
            uint8_t row = (slots_left & 7) - 1;
#else
            uint8_t row = i;
#if defined(HHKB_JIS) && HHKB_SCAN_ROW_ORDER
            row += i >= missing;
#endif
#if defined(HHKB_JIS) && !HHKB_SCAN_ROW_ORDER
            static const uint8_t populated[MATRIX_COLS] = {29, 27, 29, 31, 29, 29, 31, 29, 31, 31, 31, 31, 31, 31, 31};
            if (!(populated[col] & (1U << row)))
                continue;
#endif
#endif
            // Overlap all previous-key work with C57 discharge, not the row strobe.
            // USB times the pulse from PC8 assertion. AUTOFF retains the
            // existing timing relative to row release or mux selection.
            uint16_t discharge_start;
#if HHKB_SCAN_EARLY_DISCHARGE
            if (early) {
                discharge_start = early_start;
            } else
#endif
            {
                GPIOC->BSRR = (1U << 8);
                discharge_start = adc_autoff ? settle_start : (uint16_t)TIM2->CNT;
            }
#if HHKB_SCAN_SLOT_PROFILE
            // R2 -> R3 in C0, or the last row in C0 -> R0 in C1.
            bool probe = profile_scan && col == 0 && row == (HHKB_SCAN_SLOT_PROFILE == 2 ? MATRIX_ROWS - 1 : 2);
            bool probe_end =
                profile_scan && (HHKB_SCAN_SLOT_PROFILE == 2 ? col == 1 && row == 0 : col == 0 && row == 3);
            if (!adc_autoff && probe_end) {
                hhkb_slot_times = ((uint32_t)(uint16_t)(discharge_start - probe_start) << 16) |
                                  (uint16_t)(discharge_start - probe_release);
                hhkb_slot_pulse = probe_pulse;
            }
            if (probe)
                probe_start = discharge_start;
#endif
#if HHKB_SCAN_MODE_SPLIT
            changed |=
                scan_finish_pending(pending, prepared, cache_all_valid, current_matrix, debug_topre, capture_failed);
#else
            if (__builtin_expect(debug_topre, 0))
                scan_prepare_pending(pending, prepared, true);
            changed |= scan_process_pending(pending, prepared, cache_all_valid, current_matrix);
            if (__builtin_expect(debug_topre, 0))
                scan_report_pending(pending, false, false, true, capture_failed);
#endif
#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
            // Measure one populated position on ANSI and JIS, after one valid scan slot.
            bool profile = profile_scan && !adc_autoff && col == 0 && row == 2;
            uint16_t process_ticks = profile ? (uint16_t)(TIM2->CNT - discharge_start) : 0;
            uint16_t adc_start = 0;
#endif
            scan_wait_since(discharge_start, adc_autoff ? 4 : 2);

            uint32_t saved_primask = __get_PRIMASK();
            __disable_irq();
            GPIOC->BRR = (1U << 8);

            // Drive row strobe active (LOW)
            GPIOB->BRR = row_pins[row];
            uint16_t row_start = (uint16_t)TIM2->CNT;
#if HHKB_SCAN_SLOT_PROFILE
            if (probe)
                probe_pulse = (uint16_t)(row_start - discharge_start);
#endif
            // Prepare the ADC while the analog signal settles.
            bool started = adc_prepare_sample();
            scan_wait_since(row_start, row_settle_us);
            if (started) {
                ADC1->ISR = ADC_ISR_EOC; // Discard completion from a previous timeout.
#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
                if (profile)
                    adc_start = (uint16_t)TIM2->CNT;
#endif
                ADC1->CR |= ADC_CR_ADSTART;
            }
            // Preserve the existing analog IRQ policy. Battery AUTOFF already
            // allows Nordic SPI after triggering; USB stays masked until EOC.
            if (adc_autoff)
                __set_PRIMASK(saved_primask);
            uint16_t val = started ? adc_finish_sample() : UINT16_MAX;
#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
            uint16_t adc_ticks = profile ? (uint16_t)(TIM2->CNT - adc_start) : 0;
#endif
            GPIOB->BSRR = row_pins[row];
#if HHKB_SCAN_SLOT_PROFILE
            if (probe)
                probe_release = (uint16_t)TIM2->CNT;
#endif
#if HHKB_SCAN_EARLY_DISCHARGE
            early = !adc_autoff && row + 1 < MATRIX_ROWS;
            if (early) {
                GPIOC->BSRR = (1U << 8);
                early_start = (uint16_t)TIM2->CNT;
            }
#endif
            __set_PRIMASK(saved_primask);
#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
            if (profile && val != UINT16_MAX)
                hhkb_scan_phase_sample = ((uint32_t)process_ticks << 16) | adc_ticks;
#endif
#if HHKB_SCAN_USB_FAST || HHKB_SCAN_MODE_SPLIT
            if (adc_autoff)
#endif
                settle_start = (uint16_t)TIM2->CNT;

            if (buffer_samples)
                s_cal_samples[col][row] = val;
            // travel and pressed are assigned when this sample is processed.
            // Avoid aggregate zeroing here: GCC can emit a memset per key.
            pending->raw = val;
            pending->col = col;
            pending->row = row;
            pending->valid = true;
        }
    }
    return changed;
}

__attribute__((section(".RamFunc"), optimize(HHKB_SCAN_OPT_LEVEL))) bool
hhkb_matrix_scan_raw(matrix_row_t current_matrix[], bool adc_autoff) {
#ifdef HHKB_HYBRID
    // Stock scan wrapper reasserts sensor power and keeps PD2 LOW.
    GPIOC->BSRR = 1U << 14;
    GPIOD->BRR = 1U << 2;
#endif
    // The periodic scanner and Hybrid wake probes both start TIM2 first.
    configASSERT((RCC->APB1ENR & RCC_APB1ENR_TIM2EN) && (TIM2->CR1 & TIM_CR1_CEN));
    hhkb_record_matrix_scan();
#if !HHKB_SCAN_MODE_SPLIT
    adc_autoff = (ADC1->CFGR1 & ADC_CFGR1_AUTOFF) != 0;
#endif
    scan_adc_prepare(adc_autoff);

    // If a calibration peak-phase scan kept the OpAmp on across the skipped
    // period, turn it off for ~130 us here so R0 C0 sees the same turn-on
    // settle as in normal 1 kHz scans.
    static bool s_opamp_kept_on = false;
    if (s_opamp_kept_on) {
        GPIOC->BRR = (1U << 7) | (1U << 8);
        scan_delay_us(130);
        s_opamp_kept_on = false;
    }

    GPIOB->BSRR = HHKB_ROW_MASK; // Deselect all rows
    GPIOC->BSRR = (1U << 7);     // Enable OpAmp

    GPIOC->BSRR = (1U << 6);
    GPIOB->BRR = (1U << 15);

    bool capture = hhkb_cal_is_capturing_baseline();
    bool capture_failed = false;
    bool is_calibrating = hhkb_is_calibrating();
    bool snapshot = analog_snapshot_begin();
#ifdef DMK_ANALOG_MIDI
    bool buffer_samples = true;
#else
    bool buffer_samples = is_calibrating || snapshot;
#endif
    rt_cfg_t scan_cfg = hhkb_get_scan_cfg();
    const uint16_t *curve = ec_curve_lut;
    static uint32_t curve_revision;
    if (curve_revision != ec_curve_revision) {
        curve_revision = ec_curve_revision;
        for (uint8_t col = 0; col < MATRIX_COLS; ++col)
            for (uint8_t row = 0; row < MATRIX_ROWS; ++row)
                rt_key_reset(hhkb_get_rt_key(col, row));
    }
    uint16_t max_travel = curve ? curve[125] : 1000;
    uint16_t repeat = hhkb_repeat_config;
    repeat_press = 0;
    if (!is_calibrating && (repeat & HHKB_REPEAT_ENABLED)) {
        unsigned percent = ((repeat >> HHKB_REPEAT_DEPTH_SHIFT) & HHKB_REPEAT_DEPTH_MASK) + HHKB_REPEAT_MIN_DEPTH;
        repeat_at_bottom = percent == 100;
        repeat_press = (max_travel * percent + 99) / 100;
        repeat_release = (max_travel * (percent - HHKB_REPEAT_HYSTERESIS) + 99) / 100;
    }
    if (scan_cfg.act_pm > max_travel)
        scan_cfg.act_pm = max_travel;
    if (scan_cfg.press_pm > max_travel)
        scan_cfg.press_pm = max_travel;
    if (scan_cfg.release_pm > max_travel)
        scan_cfg.release_pm = max_travel;
    static TickType_t last_debug_sample;
    bool debug_topre = hhkb_get_debug_flag(DEBUG_FLAG_TOPRE);
    if (debug_topre) {
        TickType_t now = xTaskGetTickCount();
        debug_topre = (TickType_t)(now - last_debug_sample) >= pdMS_TO_TICKS(20);
        if (debug_topre)
            last_debug_sample = now;
    }
    rt_scan_cfg_t prepared;
    rt_prepare_scan(&prepared, &scan_cfg, curve);
    hhkb_scan_cache_prepare(&s_scan_cache, s_rt_keys, &prepared, rt_range_revision, ec_curve_revision);
    bool cache_all_valid = (s_scan_cache.rebuild_cursor == HHKB_SCAN_CACHE_CELLS);
    scan_pending_t pending = {0};

#if HHKB_SCAN_MODE_SPLIT
    // Constant mode arguments let the compiler remove AUTOFF tests from each slot.
    bool changed;
    if (adc_autoff) {
        changed = scan_acquire_matrix(current_matrix, &pending, &prepared, cache_all_valid, debug_topre, buffer_samples,
                                      &capture_failed, true);
    } else {
        changed = scan_acquire_matrix(current_matrix, &pending, &prepared, cache_all_valid, debug_topre, buffer_samples,
                                      &capture_failed, false);
    }
#else
    bool changed = scan_acquire_matrix(current_matrix, &pending, &prepared, cache_all_valid, debug_topre,
                                       buffer_samples, &capture_failed, adc_autoff);
#endif

    // Flush the last key in this pass; no sample is deferred to the next scan.
#if HHKB_SCAN_MODE_SPLIT
    changed |= scan_finish_pending(&pending, &prepared, cache_all_valid, current_matrix, debug_topre, &capture_failed);
#else
    scan_prepare_pending(&pending, &prepared, debug_topre);
    changed |= scan_process_pending(&pending, &prepared, cache_all_valid, current_matrix);
    scan_report_pending(&pending, false, false, debug_topre, &capture_failed);
#endif

    // During USB calibration peak phase, keep OpAmp on with C57 discharged
    // across the skipped period to avoid shifting R0 C0.
    if (is_calibrating && !capture && !adc_autoff) {
        GPIOC->BSRR = (1U << 8);
        s_opamp_kept_on = true;
    } else {
        GPIOC->BRR = (1U << 7);
    }
    scan_adc_idle();
    if (snapshot)
        publish_scan_snapshot(&prepared);
#ifdef DMK_ANALOG_MIDI
    publish_midi_depth(&prepared);
#endif
    // Calibration bookkeeping must not change the interval between key samples.
    if (is_calibrating) {
        for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
            for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
                if (keyboard_get_flat_key_index(row, col) < 0)
                    continue;
                scan_pending_t sample = {.raw = s_cal_samples[col][row], .col = col, .row = row, .valid = true};
                scan_report_pending(&sample, capture, true, false, &capture_failed);
            }
        }
    }
    if (capture) {
        // A missing sample must not bias the 16-frame baseline average.
        if (capture_failed)
            hhkb_calibration_start();
        else
            hhkb_cal_decrement_samples();
    }

    return changed;
}
