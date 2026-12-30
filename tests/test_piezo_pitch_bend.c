#include "hooks.h"
#include "piezo_pwm.h"
#include <assert.h>

#ifdef __APPLE__
extern const dmk_hook_subscriber_t __start_dmk_hooks[] __asm("section$start$__DATA$dmk_hooks");
#else
extern const dmk_hook_subscriber_t __start_dmk_hooks[];
#endif

static uint64_t frequency;
static uint8_t velocity;
static unsigned writes;

void piezo_pwm_init(void) {}

void piezo_pwm_set(uint64_t frequency_microhz, uint8_t new_velocity) {
    frequency = frequency_microhz;
    velocity = new_velocity;
    ++writes;
}

int main(void) {
    const dmk_hook_subscriber_t *piezo = __start_dmk_hooks;
    piezo->early_init();

    // MIDI A4 on local channel 2.
    piezo->midi_send((const uint8_t[]){0x91, 69, 80}, 3);
    assert(frequency == 440000000 && velocity == 80);

    // A bend on another channel must not change the playing note.
    piezo->midi_send((const uint8_t[]){0xe2, 127, 127}, 3);
    assert(writes == 1);

    piezo->midi_send((const uint8_t[]){0xe1, 127, 127}, 3);
    assert(frequency > 493800000 && frequency < 493900000 && velocity == 80);

    // USB bends are independent of local bends, even on the same channel.
    piezo->midi_receive((const uint8_t[]){0x0e, 0xe1, 0, 0});
    assert(writes == 2);
    piezo->midi_receive((const uint8_t[]){0x09, 0x91, 69, 80});
    assert(frequency > 391900000 && frequency < 392100000 && velocity == 80);

    piezo->midi_receive((const uint8_t[]){0x0e, 0xe1, 0, 64});
    assert(frequency == 440000000);
    piezo->midi_receive((const uint8_t[]){0x08, 0x81, 69, 0});
    assert(frequency > 493800000 && frequency < 493900000);

    piezo->midi_send((const uint8_t[]){0xe1, 0, 64}, 3);
    assert(frequency == 440000000);
    piezo->midi_send((const uint8_t[]){0x81, 69, 0}, 3);
    assert(frequency == 0 && velocity == 0);
}
