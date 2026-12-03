#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static unsigned initialized, reads, emitted;
static bool can_read = true;
static uint8_t sensor_byte = 0x42;
static bool last_pressed;

extern void keyboard_platform_init(void);
extern bool hook_process_key(uint32_t keycode, bool pressed);

bool hal_i2c_init(uint8_t sda, uint8_t scl, uint32_t freq) {
    assert(sda == 20 && scl == 21 && freq == 100000);
    initialized++;
    return true;
}

bool hal_i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len) {
    assert(initialized == 1 && addr == 0x68 && reg == 0 && len == 1);
    reads++;
    if (can_read)
        *data = sensor_byte;
    return can_read;
}

void keyboard_send_key(uint16_t keycode, bool pressed) {
    assert(keycode == 0x72);
    emitted++;
    last_pressed = pressed;
}

int main(void) {
    keyboard_platform_init();
    assert(!hook_process_key(4, true) && reads == 0 && emitted == 0);
    assert(hook_process_key(0x73, true) && reads == 1 && emitted == 1 && last_pressed);
    can_read = false;
    assert(hook_process_key(0x73, false) && reads == 1 && emitted == 2 && !last_pressed);
    assert(hook_process_key(0x73, true) && reads == 2 && emitted == 2);
    assert(hook_process_key(0x73, false) && reads == 2 && emitted == 2);
    can_read = true;
    sensor_byte = 0;
    assert(hook_process_key(0x73, true) && reads == 3 && emitted == 2);
    assert(hook_process_key(0x73, false) && reads == 3 && emitted == 2);
}
