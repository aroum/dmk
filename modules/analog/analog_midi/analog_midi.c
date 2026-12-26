#include "analog_midi.h"

static uint8_t clamp_vel(uint8_t v) {
    if (v < 1u)
        return 1u;
    if (v > 127u)
        return 127u;
    return v;
}

void analog_midi_cfg_defaults(analog_midi_cfg_t *cfg) {
    if (!cfg)
        return;
    cfg->start_pm = 100u;
    cfg->act_pm = 500u;
    cfg->reset_pm = 60u;
    cfg->min_dt_ms = 5u;
    cfg->max_dt_ms = 120u;
    cfg->min_vel = 20u;
    cfg->max_vel = 127u;
    cfg->mod_deadzone_pm = 80u;
    cfg->mod_max_pm = 950u;
    cfg->mod_hysteresis = 1u;
}

void analog_midi_key_reset(analog_midi_key_t *k) {
    if (!k)
        return;
    k->timing = false;
    k->triggered = false;
    k->start_ms = 0u;
    k->last_vel = 0u;
}

void analog_midi_mod_reset(analog_midi_mod_t *m) {
    if (!m)
        return;
    m->last_cc = 0u;
    m->initialized = false;
}

uint8_t analog_midi_velocity_from_dt(const analog_midi_cfg_t *cfg, uint32_t dt_ms) {
    if (!cfg)
        return 127u;
    uint8_t min_v = clamp_vel(cfg->min_vel);
    uint8_t max_v = clamp_vel(cfg->max_vel);
    if (max_v < min_v)
        max_v = min_v;

    if (dt_ms <= cfg->min_dt_ms || cfg->max_dt_ms <= cfg->min_dt_ms)
        return max_v;
    if (dt_ms >= cfg->max_dt_ms)
        return min_v;

    uint32_t span_dt = cfg->max_dt_ms - cfg->min_dt_ms;
    uint32_t elapsed = dt_ms - cfg->min_dt_ms;
    uint32_t span_v = (uint32_t)(max_v - min_v);
    uint32_t vel = (uint32_t)max_v - (elapsed * span_v + span_dt / 2u) / span_dt;
    return clamp_vel((uint8_t)vel);
}

uint8_t analog_midi_update_velocity(analog_midi_key_t *k, const analog_midi_cfg_t *cfg, uint16_t travel_pm,
                                    uint32_t now_ms, bool *triggered) {
    if (triggered)
        *triggered = false;
    if (!k || !cfg)
        return 0u;

    if (travel_pm <= cfg->reset_pm) {
        k->timing = false;
        k->triggered = false;
        return k->last_vel;
    }

    if (!k->timing && !k->triggered && travel_pm >= cfg->start_pm) {
        k->timing = true;
        k->start_ms = now_ms;
    }

    if (!k->triggered && travel_pm >= cfg->act_pm) {
        uint32_t dt = k->timing ? (now_ms - k->start_ms) : 0u;
        k->last_vel = analog_midi_velocity_from_dt(cfg, dt);
        k->triggered = true;
        k->timing = false;
        if (triggered)
            *triggered = true;
    }

    return k->last_vel;
}

bool analog_midi_update_modwheel(analog_midi_mod_t *m, const analog_midi_cfg_t *cfg, uint16_t travel_pm,
                                 uint8_t *cc_val) {
    if (!m || !cfg)
        return false;

    uint8_t val = 0u;
    if (travel_pm > cfg->mod_deadzone_pm) {
        if (travel_pm >= cfg->mod_max_pm || cfg->mod_max_pm <= cfg->mod_deadzone_pm) {
            val = 127u;
        } else {
            uint32_t span = (uint32_t)(cfg->mod_max_pm - cfg->mod_deadzone_pm);
            uint32_t pos = (uint32_t)(travel_pm - cfg->mod_deadzone_pm);
            val = (uint8_t)((pos * 127u + span / 2u) / span);
            if (val > 127u)
                val = 127u;
        }
    }

    if (!m->initialized) {
        m->initialized = true;
        m->last_cc = val;
        if (cc_val)
            *cc_val = val;
        return true;
    }

    uint8_t diff = val > m->last_cc ? (uint8_t)(val - m->last_cc) : (uint8_t)(m->last_cc - val);
    if (diff < cfg->mod_hysteresis && !(val == 0u && m->last_cc != 0u) && !(val == 127u && m->last_cc != 127u))
        return false;

    if (val == m->last_cc)
        return false;

    m->last_cc = val;
    if (cc_val)
        *cc_val = val;
    return true;
}
