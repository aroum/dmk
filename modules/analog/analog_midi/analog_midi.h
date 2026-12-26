#ifndef ANALOG_MIDI_H
#define ANALOG_MIDI_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ANALOG_MIDI_CC_MODWHEEL 1u

typedef struct {
    uint16_t start_pm;        /* Travel (permille) where velocity timing starts */
    uint16_t act_pm;          /* Travel (permille) where note triggers          */
    uint16_t reset_pm;        /* Travel (permille) below which key resets       */
    uint32_t min_dt_ms;       /* Fastest press duration -> max_vel              */
    uint32_t max_dt_ms;       /* Slowest press duration -> min_vel              */
    uint8_t min_vel;          /* Minimum MIDI velocity (1..127)                 */
    uint8_t max_vel;          /* Maximum MIDI velocity (1..127)                 */
    uint16_t mod_deadzone_pm; /* Travel below this maps to Mod Wheel 0          */
    uint16_t mod_max_pm;      /* Travel at/above this maps to Mod Wheel 127     */
    uint8_t mod_hysteresis;   /* Minimum CC delta required to emit an update    */
} analog_midi_cfg_t;

typedef struct {
    bool timing;
    bool triggered;
    uint32_t start_ms;
    uint8_t last_vel;
} analog_midi_key_t;

typedef struct {
    uint8_t last_cc;
    bool initialized;
} analog_midi_mod_t;

void analog_midi_cfg_defaults(analog_midi_cfg_t *cfg);
void analog_midi_key_reset(analog_midi_key_t *k);
void analog_midi_mod_reset(analog_midi_mod_t *m);

uint8_t analog_midi_velocity_from_dt(const analog_midi_cfg_t *cfg, uint32_t dt_ms);

/*
 * Feed normalized key travel (0..1000 permille) and current timestamp (ms).
 * Sets *triggered = true on the sample where travel crosses act_pm and returns
 * the computed MIDI velocity (1..127).
 */
uint8_t analog_midi_update_velocity(analog_midi_key_t *k, const analog_midi_cfg_t *cfg, uint16_t travel_pm,
                                    uint32_t now_ms, bool *triggered);

/*
 * Map normalized key travel (0..1000 permille) to MIDI Mod Wheel (CC 1, 0..127).
 * Returns true and writes *cc_val when the value changes beyond mod_hysteresis.
 */
bool analog_midi_update_modwheel(analog_midi_mod_t *m, const analog_midi_cfg_t *cfg, uint16_t travel_pm,
                                 uint8_t *cc_val);

#ifdef __cplusplus
}
#endif

#endif // ANALOG_MIDI_H
