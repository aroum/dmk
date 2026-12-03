#ifndef CLASSIC_MATRIX_H
#define CLASSIC_MATRIX_H

#include "config.h"
#include "ec_settings.h"
#include <stdbool.h>
#include <stdint.h>

typedef uint16_t matrix_row_t;

#define HHKB_SCAN_TIMER_TICKS_PER_US 4U

#ifdef __cplusplus
extern "C" {
#endif

void hhkb_matrix_hardware_init(void);
// adc_autoff is the mode applied by the matrix task before scanning.
bool hhkb_matrix_scan_raw(matrix_row_t current_matrix[], bool adc_autoff);
#ifdef HHKB_SCAN_DIAGNOSTICS
void hhkb_get_scan_diagnostics(uint32_t *scan_us, uint32_t *scan_max_us, uint32_t *work_max_us, uint32_t *missed,
                               uint32_t *q_full);
void hhkb_reset_scan_diagnostics_peaks(void);
void hhkb_note_rt_rebuild(uint32_t ms);
void hhkb_get_rt_rebuild(uint32_t *ms, uint32_t *count);
#endif

#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
// Upper half: processing ticks. Lower half: ADC ticks. Zero until sampled.
extern volatile uint32_t hhkb_scan_phase_sample;
#endif

#ifdef __cplusplus
}
#endif

#endif // CLASSIC_MATRIX_H
