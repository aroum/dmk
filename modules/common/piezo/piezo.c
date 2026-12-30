#include "config.h"
#include "hooks.h"
#include "piezo.h"

#include "FreeRTOS.h"
#include "semphr.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include <string.h>

#ifndef PIEZO_DUTY_PERCENT
#define PIEZO_DUTY_PERCENT 50
#endif

#ifndef PIEZO_OCTAVE_SHIFT
#define PIEZO_OCTAVE_SHIFT 0
#endif

_Static_assert(PIEZO_OCTAVE_SHIFT >= 0 && PIEZO_OCTAVE_SHIFT <= 5, "Piezo octave shift must be 0–5");
_Static_assert(PIEZO_DUTY_PERCENT > 0 && PIEZO_DUTY_PERCENT <= 50, "Piezo duty must be 1–50 percent");

typedef struct {
    uint8_t source_channel;
    uint8_t note;
    uint8_t velocity;
} Voice;

static StaticSemaphore_t lock_storage;
static SemaphoreHandle_t lock;
// shortcut: retain the 32 most recent held notes, increase capacity if larger MIDI chords need fallback.
static Voice voices[32];
static unsigned voice_count;
static unsigned slice;
static unsigned channel;

__attribute__((weak)) void dmk_piezo_note_feedback(uint8_t note, uint8_t velocity) {
    (void)note;
    (void)velocity;
}

static Voice current_voice(void) {
    return voice_count ? voices[voice_count - 1] : (Voice){.note = DMK_PIEZO_SILENT};
}

static void play(Voice voice) {
    pwm_config config = pwm_get_default_config();
    if (!voice.velocity) {
        pwm_init(slice, &config, false);
    } else {
        // Octave -1 base frequencies in microhertz, with A4 = 440 Hz.
        static const uint32_t base[] = {
            8175799, 8661957, 9177024, 9722718, 10301072, 10913382,
            11562326, 12249857, 12978272, 13750000, 14567618, 15433853,
        };
        unsigned octave = voice.note / 12 + PIEZO_OCTAVE_SHIFT;
        unsigned semitone = voice.note % 12;
        // Keep high incoming pitches in the MIDI range without changing their pitch class.
        while (12 * octave + semitone > 127)
            --octave;
        uint64_t frequency = (uint64_t)base[semitone] << octave;
        uint32_t cycles = (clock_get_hz(clk_sys) * UINT64_C(1000000) + frequency / 2) / frequency;
        // Up/down counting doubles the available period for low notes at higher clock speeds.
        bool phase_correct = cycles > 255u * 65535u;
        if (phase_correct)
            cycles = (cycles + 1) / 2;
        uint32_t divider = (cycles + 65534) / 65535;
        uint32_t period = (cycles + divider / 2) / divider;
        uint32_t level = (period * PIEZO_DUTY_PERCENT * voice.velocity + 6350) / 12700;

        pwm_config_set_clkdiv_int(&config, divider);
        pwm_config_set_phase_correct(&config, phase_correct);
        pwm_config_set_wrap(&config, period - !phase_correct);
        pwm_init(slice, &config, false);
        pwm_set_chan_level(slice, channel, level ? level : 1);
        pwm_set_enabled(slice, true);
    }
    dmk_piezo_note_feedback(voice.note, voice.velocity);
}

static void handle_midi(uint8_t source, const uint8_t *msg) {
    uint8_t type = msg[0] & 0xf0;
    uint8_t note = msg[1];
    uint8_t velocity = msg[2];
    bool clear_channel = type == 0xb0 && (note == 120 || note == 123);
    if ((!clear_channel && type != 0x80 && type != 0x90) || note > 127 || velocity > 127)
        return;

    uint8_t source_channel = source | (msg[0] & 0xf);
    xSemaphoreTake(lock, portMAX_DELAY);
    Voice previous = current_voice();
    unsigned remaining = 0;
    for (unsigned i = 0; i < voice_count; ++i) {
        Voice voice = voices[i];
        if (voice.source_channel != source_channel || (!clear_channel && voice.note != note))
            voices[remaining++] = voice;
    }
    voice_count = remaining;
    if (type == 0x90 && velocity) {
        if (voice_count == sizeof(voices) / sizeof(voices[0])) {
            --voice_count;
            memmove(voices, voices + 1, voice_count * sizeof(voices[0]));
        }
        voices[voice_count++] = (Voice){source_channel, note, velocity};
    }
    Voice current = current_voice();
    if (previous.note != current.note || previous.velocity != current.velocity)
        play(current);
    xSemaphoreGive(lock);
}

static void midi_send(const uint8_t *msg, uint8_t len) {
    if (len == 3)
        handle_midi(0, msg);
}

static void midi_receive(const uint8_t *packet) {
    uint8_t cin = packet[0] & 0xf;
    if ((cin == 8 || cin == 9 || cin == 11) && cin == (packet[1] >> 4))
        handle_midi(0x10, packet + 1);
}

static void init(void) {
    lock = xSemaphoreCreateMutexStatic(&lock_storage);
    slice = pwm_gpio_to_slice_num(PIEZO_PIN);
    channel = pwm_gpio_to_channel(PIEZO_PIN);
    pwm_config config = pwm_get_default_config();
    pwm_init(slice, &config, false);
    gpio_set_function(PIEZO_PIN, GPIO_FUNC_PWM);
}

void dmk_piezo_refresh_feedback(void) {
    xSemaphoreTake(lock, portMAX_DELAY);
    Voice voice = current_voice();
    dmk_piezo_note_feedback(voice.note, voice.velocity);
    xSemaphoreGive(lock);
}

DMK_HOOK_SUBSCRIBER(piezo_hooks, .early_init = init, .midi_send = midi_send, .midi_receive = midi_receive);
