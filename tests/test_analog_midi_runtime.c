#include "analog_midi_runtime.h"
#include "keys.h"
#include <assert.h>

static uint8_t cc, value, velocity;
static unsigned messages;
static int16_t bend;
static uint8_t current_channel;
static struct { uint8_t channel, control; int16_t value; } events[128];
static unsigned event_count;

static void record(uint8_t channel, uint8_t control, int16_t level) {
    assert(event_count < sizeof(events) / sizeof(events[0]));
    events[event_count].channel = channel;
    events[event_count].control = control;
    events[event_count++].value = level;
}

uint8_t dmk_midi_channel(void) {
    return current_channel;
}

void dmk_midi_analog_cc(uint8_t channel, uint8_t controller, uint8_t level) {
    record(channel, controller, level);
    cc = controller;
    value = level;
    ++messages;
}

void dmk_midi_analog_pitchbend(uint8_t channel, int16_t amount) {
    record(channel, 128, amount);
    bend = amount;
    ++messages;
}

bool dmk_midi_process_keycode_velocity(uint32_t key, bool pressed, uint8_t level) {
    assert(key == MIDI_NOTE_C_0 && pressed);
    velocity = level;
    return true;
}

int main(void) {
    assert(!analog_midi_poll() && bend == 0 && messages == 0);

    analog_midi_sample(0, 100, 20);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_NOTE_C_0, true));
    assert(velocity > 0);
    uint8_t slow_velocity = velocity;

    analog_midi_sample(0, 0, 21);
    analog_midi_end_scan();
    analog_midi_sample(0, 500, 22);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_NOTE_C_0, true));
    assert(velocity > slow_velocity);
    const uint8_t fast_velocity = velocity;

    analog_midi_sample(0, 400, 25);
    analog_midi_end_scan();
    analog_midi_sample(0, 500, 45);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_NOTE_C_0, true));
    assert(velocity > 0 && velocity < fast_velocity);

    assert(analog_midi_process_key(0, MIDI_MODULATION, true));
    assert(cc == 1 && value == 63);
    analog_midi_sample(0, 1000, 46);
    analog_midi_end_scan();
    assert(analog_midi_poll() && value == 127);
    assert(analog_midi_process_key(0, MIDI_MODULATION, false));
    assert(value == 0 && !analog_midi_poll());

    analog_midi_sample(0, 250, 47);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_SUSTAIN, true));
    assert(cc == 64 && value == 31);
    assert(analog_midi_process_key(0, MIDI_SUSTAIN, false));
    assert(cc == 64 && value == 0);

    analog_midi_sample(0, 1000, 48);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_PITCH_BEND_UP, true));
    assert(bend == 8191);
    analog_midi_sample(1, 1000, 49);
    analog_midi_end_scan();
    assert(analog_midi_process_key(1, MIDI_PITCH_BEND_DOWN, true));
    assert(bend == 0);
    assert(analog_midi_process_key(0, MIDI_PITCH_BEND_UP, false));
    assert(bend == -8192);
    assert(analog_midi_process_key(1, MIDI_PITCH_BEND_DOWN, false));
    assert(bend == 0 && !analog_midi_poll());

    // Competing keys for the same CC use the strongest level and resume the
    // weaker key after release, without redundant messages on unchanged scans.
    analog_midi_sample(0, 500, 50);
    analog_midi_sample(1, 1000, 50);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_CC(7, 80), true));
    assert(cc == 7 && value == 40);
    assert(analog_midi_process_key(1, MIDI_CC(7, 100), true));
    assert(value == 100);
    unsigned before = messages;
    assert(analog_midi_poll() && messages == before);
    assert(analog_midi_process_key(1, MIDI_CC(7, 100), false));
    assert(value == 40);

    // Moving a held control to a new channel clears the old channel first.
    event_count = 0;
    current_channel = 3;
    assert(analog_midi_poll());
    assert(event_count == 2);
    assert(events[0].channel == 0 && events[0].control == 7 && events[0].value == 0);
    assert(events[1].channel == 3 && events[1].control == 7 && events[1].value == 40);
    assert(analog_midi_process_key(0, MIDI_CC(7, 80), false));
    assert(value == 0 && !analog_midi_poll());

    // Channel changes also center an active pitch bend on the old channel.
    assert(analog_midi_process_key(1, MIDI_PITCH_BEND_DOWN, true));
    assert(bend == -8192);
    event_count = 0;
    current_channel = 4;
    assert(analog_midi_poll());
    assert(event_count == 2);
    assert(events[0].channel == 3 && events[0].control == 128 && events[0].value == 0);
    assert(events[1].channel == 4 && events[1].control == 128 && events[1].value == -8192);
    assert(analog_midi_process_key(1, MIDI_PITCH_BEND_DOWN, false));
    assert(bend == 0 && !analog_midi_poll());

    assert(!analog_midi_process_key(6, MIDI_MODULATION, true));
    assert(!analog_midi_process_key(0, MIDI_CC_TOGGLE(1), true));
    assert(!analog_midi_process_key(0, MIDI_OCTAVE_UP, true));
    assert(!analog_midi_process_key(0, MIDI_TRANSPOSE_UP, true));

#if defined(ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS) && ANALOG_MIDI_FULL_VELOCITY_PM_PER_MS == 100u
    // At the HHKB scale, presses that previously clipped at 127 stay distinct.
    analog_midi_sample(0, 0, 100);
    analog_midi_end_scan();
    analog_midi_sample(0, 100, 104);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_NOTE_C_0, true) && velocity == 31);

    analog_midi_sample(0, 0, 110);
    analog_midi_end_scan();
    analog_midi_sample(0, 300, 114);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_NOTE_C_0, true) && velocity == 95);

    analog_midi_sample(0, 800, 118);
    analog_midi_end_scan();
    assert(analog_midi_process_key(0, MIDI_NOTE_C_0, true) && velocity == 127);
#endif
}
