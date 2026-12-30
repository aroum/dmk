#include "analog_midi_runtime.h"
#include "config.h"
#include "keys.h"
#include "midi.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

#ifndef ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS
#define ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS 20u
#endif
_Static_assert(ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS > 0, "MIDI velocity scale must be positive");

_Static_assert(NUM_KEYS <= UINT8_MAX, "Analog MIDI uses 8-bit physical key indices");

static uint16_t scan_depth[NUM_KEYS], published_depth[NUM_KEYS];
static uint8_t scan_velocity[NUM_KEYS], published_velocity[NUM_KEYS];
enum { CC_COUNT = 128, BEND_DOWN = CC_COUNT + 1, BEND_UP, VELOCITY_RELEASE_MARGIN = 8 };
static uint8_t held[NUM_KEYS], held_limit[NUM_KEYS];
static uint8_t active_controls;
static bool controls_dirty;
static uint32_t last_scan_time, scan_time;
static uint8_t cc_sent[CC_COUNT];
static int16_t bend_sent;
static uint8_t sent_channel;
static bool sent_valid;

void analog_midi_sample(uint8_t index, uint16_t depth, uint32_t now) {
    if (index >= NUM_KEYS) return;
    if (depth > 1000) depth = 1000;
    uint32_t elapsed = now - last_scan_time;
    uint16_t previous = scan_depth[index];
    // Rapid Trigger can retrigger before a key has returned to its resting position.
    if (!depth || depth + VELOCITY_RELEASE_MARGIN < previous) {
        scan_velocity[index] = 0;
    } else if (depth > previous && elapsed && elapsed <= 1000) {
        uint32_t speed = ((uint32_t)(depth - previous) * 127u) /
                         (elapsed * ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS);
        if (speed > 127) speed = 127;
        if (speed > scan_velocity[index]) scan_velocity[index] = (uint8_t)speed;
    }
    scan_depth[index] = depth;
    scan_time = now;
}
void analog_midi_end_scan(void) {
    taskENTER_CRITICAL();
    memcpy(published_depth, scan_depth, sizeof(published_depth));
    memcpy(published_velocity, scan_velocity, sizeof(published_velocity));
    taskEXIT_CRITICAL();
    last_scan_time = scan_time;
}

static int cc_for_key(uint32_t key) {
    if ((key & 0xFF000000u) == 0x21000000u) return (key >> 8) & 0x7f;
    if (key >= MIDI_CC_VAL_127_BASE && key < MIDI_CC_VAL_127_BASE + 16) return key - MIDI_CC_VAL_127_BASE;
    switch (key) {
    case MIDI_MODULATION: return 1;
    case MIDI_SUSTAIN: return 64;
    case MIDI_PORTAMENTO: return 65;
    case MIDI_SOSTENUTO: return 66;
    case MIDI_SOFT: return 67;
    case MIDI_LEGATO: return 68;
    default: return -1;
    }
}

bool analog_midi_process_key(uint8_t index, uint32_t key, bool pressed) {
    if (index >= NUM_KEYS) return false;
    if (key >= MIDI_NOTE_C_0 && key <= MIDI_NOTE_B_5) {
        uint8_t velocity;
        taskENTER_CRITICAL();
        velocity = published_velocity[index];
        taskEXIT_CRITICAL();
        return dmk_midi_process_keycode_velocity(key, pressed, velocity);
    }
    int control = cc_for_key(key);
    if (control < 0 && key != MIDI_PITCH_BEND_DOWN && key != MIDI_PITCH_BEND_UP)
        return false;
    if (!pressed) {
        if (held[index])
            --active_controls;
        held[index] = 0;
    } else {
        if (!held[index])
            ++active_controls;
        if (control >= 0)
            held[index] = (uint8_t)(control + 1);
        else
            held[index] = key == MIDI_PITCH_BEND_DOWN ? BEND_DOWN : BEND_UP;
        held_limit[index] = (key & 0xFF000000u) == 0x21000000u ? key & 0x7f : 127;
    }
    controls_dirty = true;
    analog_midi_poll();
    return true;
}

bool analog_midi_poll(void) {
    if (!controls_dirty && !active_controls)
        return false;
    controls_dirty = false;

    uint16_t depth[NUM_KEYS];
    uint8_t cc[CC_COUNT] = {0};
    uint16_t up = 0, down = 0;
    taskENTER_CRITICAL();
    for (unsigned i = 0; i < NUM_KEYS; i++) depth[i] = published_depth[i];
    taskEXIT_CRITICAL();
    for (unsigned i = 0; i < NUM_KEYS; i++) {
        uint8_t code = held[i];
        if (!code)
            continue;
        if (code <= CC_COUNT) {
            uint8_t value = (uint32_t)depth[i] * held_limit[i] / 1000u;
            if (value > cc[code - 1]) cc[code - 1] = value;
        } else if (code == BEND_UP && depth[i] > up) up = depth[i];
        else if (code == BEND_DOWN && depth[i] > down) down = depth[i];
    }
    uint8_t channel = dmk_midi_channel();
    if (sent_valid && sent_channel != channel) {
        for (unsigned i = 0; i < CC_COUNT; i++) if (cc_sent[i]) dmk_midi_analog_cc(sent_channel, i, 0);
        if (bend_sent) dmk_midi_analog_pitchbend(sent_channel, 0);
        memset(cc_sent, 0, sizeof(cc_sent));
        bend_sent = 0;
    }
    sent_channel = channel;
    sent_valid = true;
    for (unsigned i = 0; i < CC_COUNT; i++) if (cc_sent[i] != cc[i]) {
        dmk_midi_analog_cc(channel, i, cc[i]);
        cc_sent[i] = cc[i];
    }
    int32_t difference = (int32_t)up - down;
    int16_t bend = difference >= 0 ? difference * 8191 / 1000 : difference * 8192 / 1000;
    if (bend != bend_sent) {
        dmk_midi_analog_pitchbend(channel, bend);
        bend_sent = bend;
    }
    return active_controls != 0;
}
