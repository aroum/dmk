#include "socd.h"

#include "keys.h"
#include <assert.h>

TickType_t g_mock_ticks;

static const uint8_t keys[] = {K_W, K_S, K_A, K_D, K_B};
static unsigned reported[sizeof(keys)];
static unsigned reports;

void keyboard_send_key(uint16_t key, bool pressed) {
    unsigned index = 0;
    while (index < sizeof(keys) && keys[index] != key)
        ++index;
    assert(index < sizeof(keys));
    if (!pressed)
        assert(reported[index]);
    reported[index] += pressed ? 1 : -1;
    ++reports;
    if (socd_config & 1) {
        // The production path must release the losing direction before pressing the winner.
        assert(!(reported[0] && reported[1]));
        assert(!(reported[2] && reported[3]));
    }
}

static void key(uint8_t code, bool pressed, bool consumed) {
    assert(socd_process_key(code, pressed) == consumed);
    if (!consumed)
        keyboard_send_key(code, pressed);
}

static void expect(unsigned w, unsigned s, unsigned a, unsigned d) {
    assert(reported[0] == w && reported[1] == s && reported[2] == a && reported[3] == d);
}

static void setting(uint8_t offset, uint8_t value) {
    uint8_t read = 255;
    assert(socd_via(0x07, SOCD_VIA_FIRST + offset, value, &read));
    assert(socd_via(0x08, SOCD_VIA_FIRST + offset, 0, &read));
    assert(read == value);
}

static TickType_t poll(TickType_t advance) {
    g_mock_ticks += advance;
    return socd_check_timeouts(g_mock_ticks);
}

static void test_disabled(void) {
    assert(socd_config == 0);
    setting(4, 31); // A delay alone must do nothing.
    assert(poll(0) == portMAX_DELAY);
    key(K_A, true, false);
    key(K_D, true, false);
    key(K_W, true, false);
    key(K_S, true, false);
    expect(1, 1, 1, 1);
    key(K_A, false, false);
    key(K_D, false, false);
    key(K_W, false, false);
    key(K_S, false, false);
    assert(poll(100) == portMAX_DELAY && reports == 8);
    expect(0, 0, 0, 0);
}

static void test_modes(void) {
    setting(4, 0);
    setting(0, 1);
    key(K_A, true, true);
    key(K_D, true, true);
    key(K_W, true, true);
    key(K_S, true, true);
    expect(0, 1, 0, 1);
    key(K_D, false, true);
    key(K_S, false, true);
    expect(1, 0, 1, 0);
    key(K_W, false, true);
    key(K_A, false, true);

    setting(1, 1);
    setting(2, 1); // S over W; horizontal uses the default A over D.
    key(K_S, true, true);
    key(K_W, true, true);
    key(K_D, true, true);
    key(K_A, true, true);
    expect(0, 1, 1, 0);
    key(K_S, false, true);
    key(K_A, false, true);
    expect(1, 0, 0, 1);
    key(K_W, false, true);
    key(K_D, false, true);

    setting(1, 2);
    key(K_W, true, true);
    key(K_S, true, true);
    key(K_D, true, true);
    key(K_A, true, true);
    expect(0, 0, 0, 0);
    key(K_W, false, true);
    key(K_A, false, true);
    expect(0, 1, 0, 1);
    key(K_S, false, true);
    key(K_D, false, true);
}

static void test_delay(void) {
    setting(1, 0);
    setting(4, 10);
    g_mock_ticks = UINT32_MAX - 4;
    key(K_A, true, true);
    expect(0, 0, 1, 0);
    key(K_D, true, true);
    expect(0, 0, 0, 0);
    assert(poll(3) == 7);
    key(K_B, true, false);
    assert(reported[4] == 1);
    key(K_B, false, false);
    key(K_W, true, true);
    key(K_S, true, true);
    assert(poll(6) == 1);
    expect(0, 0, 0, 0);
    assert(poll(1) == 3);
    expect(0, 0, 0, 1);

    key(K_D, false, true);
    key(K_S, false, true); // The pending S press is cancelled and W is scheduled.
    key(K_W, false, true); // Release W before its deadline.
    assert(poll(9) == 1);
    expect(0, 0, 0, 0);
    assert(poll(1) == portMAX_DELAY);
    expect(0, 0, 1, 0);
    key(K_A, false, true);

    setting(1, 2);
    key(K_W, true, true);
    key(K_S, true, true);
    assert(poll(20) == portMAX_DELAY);
    expect(0, 0, 0, 0);
    key(K_W, false, true);
    assert(poll(9) == 1);
    expect(0, 0, 0, 0);
    assert(poll(1) == portMAX_DELAY);
    expect(0, 1, 0, 0);
    key(K_S, false, true);
}

static void test_reconfiguration_and_duplicates(void) {
    setting(1, 0);
    key(K_A, true, true);
    key(K_A, true, true);
    key(K_A, false, true);
    expect(0, 0, 1, 0);
    key(K_D, true, true);
    expect(0, 0, 0, 0);
    setting(0, 0);
    assert(poll(0) == portMAX_DELAY);
    expect(0, 0, 1, 1);
    setting(0, 1);
    assert(poll(0) == portMAX_DELAY);
    expect(0, 0, 0, 1);
    key(K_A, false, true);
    key(K_D, false, true);
    expect(0, 0, 0, 0);

    uint8_t reply = 255;
    assert(!socd_via(0x07, 68, 2, &reply));
    assert(!socd_via(0x07, 69, 3, &reply));
    assert(!socd_via(0x07, 72, 32, &reply));
    assert(!socd_via(0x08, 73, 0, &reply));
    assert(!socd_via(0x09, 72, 0, &reply));
    assert(socd_via(0x08, 72, 0, &reply) && reply == 10);
}

int main(void) {
    test_disabled();
    test_modes();
    test_delay();
    test_reconfiguration_and_duplicates();
    return 0;
}
