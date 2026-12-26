#include "FreeRTOS.h"
#include "config.h"
#include "hardware/flash.h"
#include "keys.h"
#include "oneshot.h"
#include "pico/critical_section.h"
#include "pico/multicore.h"
#include "pico/platform.h"
#include "predict.h"
#include "s1_rank.h"
#include "task.h"
#include "usb.h"
#include "ytsuken.h"

#include <string.h>

static const uint8_t group_keys[T8_GROUPS] = {K_B, K_F, K_T, K_J, K_H, K_C, K_N, K_Y};
static uint8_t groups[T8_WORD_MAX], length, captured_groups;
static bool uppercase, captured_space, captured_backspace;
static TaskHandle_t keyboard_owner;

static critical_section_t context_lock;
static uint8_t previous[MODEL_WORD_MAX + 1];
static int8_t letter_scores[T8_ALPHABET + 1];
static uint32_t submitted = 1, answered;
static volatile bool worker_ready;

void __real_usb_process_key(uint16_t key, bool pressed);
void __real_flash_range_erase(uint32_t offset, size_t count);
void __real_flash_range_program(uint32_t offset, const uint8_t *data, size_t count);

static bool still_current(void *context) {
    critical_section_enter_blocking(&context_lock);
    bool current = *(const uint32_t *)context == submitted;
    critical_section_exit(&context_lock);
    return current;
}

static void worker(void) {
    multicore_lockout_victim_init();
    worker_ready = true;
    __sev();
    nizkoteno_neural_init();
    uint32_t seen = 0;
    for (;;) {
        ModelInput request = {0};
        critical_section_enter_blocking(&context_lock);
        uint32_t generation = submitted;
        memcpy(request.previous, previous, sizeof(previous));
        critical_section_exit(&context_lock);
        if (generation == seen) {
            __wfe();
            continue;
        }
        seen = generation;
        if (!nizkoteno_neural_prepare(&request, still_current, &generation))
            continue;

        int8_t scores[T8_ALPHABET + 1] = {0};
        for (unsigned i = 1; i <= T8_ALPHABET; ++i)
            scores[i] = (int8_t)nizkoteno_neural_completion(i);
        critical_section_enter_blocking(&context_lock);
        if (generation == submitted) {
            memcpy(letter_scores, scores, sizeof(scores));
            answered = generation;
        }
        critical_section_exit(&context_lock);
    }
}

void keyboard_platform_init(void) {
    keyboard_owner = xTaskGetCurrentTaskHandle();
    critical_section_init(&context_lock);
    multicore_launch_core1(worker);
    while (!worker_ready)
        __wfe();
}

// Park core 1 in the SDK's SRAM handler before the flash writer disables XIP.
void __wrap_flash_range_erase(uint32_t offset, size_t count) {
    bool lockout = worker_ready;
    if (lockout)
        multicore_lockout_start_blocking();
    __real_flash_range_erase(offset, count);
    if (lockout)
        multicore_lockout_end_blocking();
}

void __wrap_flash_range_program(uint32_t offset, const uint8_t *data, size_t count) {
    bool lockout = worker_ready;
    if (lockout)
        multicore_lockout_start_blocking();
    __real_flash_range_program(offset, data, count);
    if (lockout)
        multicore_lockout_end_blocking();
}

static void set_previous(const uint8_t *word) {
    critical_section_enter_blocking(&context_lock);
    memcpy(previous, word, sizeof(previous));
    ++submitted;
    critical_section_exit(&context_lock);
    __sev();
}

static void reset_input(void) {
    length = 0;
    const uint8_t empty[MODEL_WORD_MAX + 1] = {0};
    set_previous(empty);
}

static void tap(uint16_t key) {
    __real_usb_process_key(key, true);
    __real_usb_process_key(key, false);
}

void nizkoteno_t8_tab(void) {
    reset_input();
    oneshot_on_key_press(K_TAB);
    tap(K_TAB);
    oneshot_on_key_release();
}

static void commit_word(void) {
    uint8_t context[MODEL_WORD_MAX + 1];
    int8_t neural[T8_ALPHABET + 1];
    critical_section_enter_blocking(&context_lock);
    memcpy(context, previous, sizeof(context));
    bool ready = submitted == answered;
    if (ready)
        memcpy(neural, letter_scores, sizeof(neural));
    critical_section_exit(&context_lock);

    uint8_t word[MODEL_WORD_MAX + 1] = {0};
    t8_predict(groups, length, context, ready ? neural : NULL, word);
    bool found = word[0] != 0;
    if (!found) {
        for (unsigned i = 0; i < length; ++i)
            word[i] = t8_group_leader(groups[i]);
    }
    for (unsigned i = 0; i < length; ++i) {
        uint8_t key = nizkoteno_ytsuken_hid[word[i]];
        if (i == 0 && uppercase) {
            usb_process_key_with_modifiers(MOD_LSHIFT, key, true);
            usb_process_key_with_modifiers(MOD_LSHIFT, key, false);
        } else {
            tap(key);
        }
    }
    tap(K_SPC);
    if (found)
        set_previous(word);
    else
        reset_input();
    length = 0;
}

void __wrap_usb_process_key(uint16_t key, bool pressed) {
    if (!keyboard_owner || xTaskGetCurrentTaskHandle() != keyboard_owner) {
        __real_usb_process_key(key, pressed);
        return;
    }
    uint8_t mods = usb_get_effective_modifiers();
    bool shortcut = (mods & ~(MOD_LSHIFT | MOD_RSHIFT)) != 0;
    for (unsigned group = 0; group < T8_GROUPS; ++group) {
        if (key != group_keys[group])
            continue;
        uint8_t mask = 1u << group;
        if (!pressed && (captured_groups & mask)) {
            captured_groups &= (uint8_t)~mask;
            return;
        }
        if (pressed && !shortcut) {
            captured_groups |= mask;
            if (length == T8_WORD_MAX)
                return;
            if (!length)
                uppercase = mods != 0;
            groups[length++] = (uint8_t)group;
            return;
        }
        break;
    }
    if (!pressed && ((key == K_SPC && captured_space) || (key == K_BSPC && captured_backspace))) {
        if (key == K_SPC)
            captured_space = false;
        else
            captured_backspace = false;
        return;
    }
    if (pressed && !shortcut && length && key == K_BSPC) {
        --length;
        captured_backspace = true;
        return;
    }
    if (pressed && !mods && length && key == K_SPC) {
        captured_space = true;
        commit_word();
        return;
    }
    if (pressed && key < 0xe0 && key != K_SPC)
        reset_input();
    __real_usb_process_key(key, pressed);
}
