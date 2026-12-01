#include "hooks.h"
#include "keys.h"

extern uint32_t dmk_rust_blocks_key(uint32_t keycode, uint32_t blocked_keycode);

bool hook_process_key(uint32_t keycode, bool pressed) {
    (void)pressed;
    return dmk_rust_blocks_key(keycode, K_F24) != 0;
}
