#include "studio_completion.h"

#include "FreeRTOS.h"
#include "dmk_platform_usb.h"
#include "hooks.h"
#include "keyboard.h"
#include "keys.h"
#include "model.h"
#include "oneshot.h"
#include "studio_typo.h"
#include "task.h"
#include "task_internal.h"
#include "usb.h"

#include <stdint.h>
#include <string.h>

enum {
    CONTEXT = 40,
    SUFFIX = 8,
    // A correction must fit in the transport queue along with the Space.
    MAX_REWRITE_TAPS = 12,
};

_Static_assert(CONTEXT + SUFFIX + 1 <= MS_CONTEXT, "Completion must fit the model context");
_Static_assert(TASK_PRIO_KEYBOARD > tskIDLE_PRIORITY && TASK_PRIO_MATRIX > tskIDLE_PRIORITY &&
                   TASK_PRIO_USBD > tskIDLE_PRIORITY,
               "Input tasks must preempt inference");

extern const uint8_t studio_completion_model[];

static TaskHandle_t worker;
static volatile bool enabled, autocorrect_enabled;
static bool correction_boundary_known;
static uint8_t correction_target;
static uint32_t repeatable_key;
static TickType_t repeatable_pressed_at;
static uint8_t correction[STUDIO_TYPO_WORD_MAX];
static uint8_t correction_length, typed_length;
static bool consumed_tab;
static uint8_t context[CONTEXT];
static uint8_t context_length;
static uint8_t suggestion[SUFFIX];
static uint8_t suggestion_length;
static uint32_t revision;

// Called with the scheduler excluded. Output is valid only for this exact context.
static void invalidate(void) {
    ++revision;
    suggestion_length = 0;
    correction_length = 0;
}

void studio_completion_set_enabled(bool value) {
    taskENTER_CRITICAL();
    enabled = value;
    context_length = 0;
    correction_boundary_known = false;
    invalidate();
    taskEXIT_CRITICAL();
}

void studio_autocorrect_set_enabled(bool value) {
    taskENTER_CRITICAL();
    autocorrect_enabled = value;
    repeatable_key = 0;
    correction_boundary_known = false;
    correction_length = 0;
    taskEXIT_CRITICAL();
}

static void append_symbol(uint8_t symbol) {
    if (context_length == CONTEXT) {
        memmove(context, context + 1, CONTEXT - 1);
        --context_length;
    }
    context[context_length++] = symbol;
}

static void reset_context(void) {
    taskENTER_CRITICAL();
    correction_boundary_known = false;
    if (context_length) {
        context_length = 0;
        invalidate();
    }
    taskEXIT_CRITICAL();
}

static void on_mouse_report(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan) {
    (void)x;
    (void)y;
    (void)wheel;
    (void)pan;
    if (buttons)
        reset_context();
}

static void tap_key(uint16_t usage) {
    keyboard_send_key(usage, true);
    keyboard_send_key(usage, false);
}

// The keyboard task edits before forwarding the physical Space, so a later
// keystroke cannot overtake the replacement. Never wait for inference here.
static void try_correct(uint8_t target, uint8_t modifiers) {
    uint8_t suffix[STUDIO_TYPO_WORD_MAX], erase = 0, insert = 0;
    taskENTER_CRITICAL();
    if (autocorrect_enabled && correction_boundary_known && correction_length && !modifiers && !oneshot_has_active() &&
        target && correction_target == target) {
        const uint8_t start = context_length - typed_length;
        uint8_t common = 0;
        while (common < typed_length && common < correction_length && context[start + common] == correction[common])
            ++common;
        erase = typed_length - common;
        insert = correction_length - common;
        const unsigned taps = erase + insert;
        if (taps <= MAX_REWRITE_TAPS && studio_typing_target(2U * (taps + 1U)) == target) {
            context_length = start + common;
            memcpy(suffix, correction + common, insert);
            for (uint8_t i = 0; i < insert; ++i)
                append_symbol(suffix[i]);
        } else {
            erase = insert = 0;
        }
    }
    invalidate();
    taskEXIT_CRITICAL();

    for (uint8_t i = 0; i < erase; ++i)
        tap_key(K_BSPC);
    for (uint8_t i = 0; i < insert; ++i)
        tap_key(K_A + suffix[i] - MODEL_A);
}

static bool process_key(uint32_t key, bool pressed) {
    if (key == K_TAB && !pressed) {
        const bool consumed = consumed_tab;
        consumed_tab = false;
        return consumed;
    }
    if (!pressed) {
        if (autocorrect_enabled && key == repeatable_key) {
            repeatable_key = 0;
            if (xTaskGetTickCount() - repeatable_pressed_at >= pdMS_TO_TICKS(200)) {
                taskENTER_CRITICAL();
                correction_boundary_known = false;
                correction_length = 0;
                taskEXIT_CRITICAL();
            }
        }
        return false;
    }
    if (!enabled && !autocorrect_enabled)
        return false;
    if (key == K_TAB && enabled) {
        uint8_t suffix[SUFFIX], length = 0;
        taskENTER_CRITICAL();
        if (enabled && !usb_get_effective_modifiers() && !oneshot_has_active()) {
            length = suggestion_length;
            memcpy(suffix, suggestion, length);
            for (uint8_t i = 0; i < length; ++i)
                append_symbol(suffix[i]);
        }
        if (!length) {
            context_length = 0;
            correction_boundary_known = false;
        }
        invalidate();
        taskEXIT_CRITICAL();

        consumed_tab = length != 0;
        for (uint8_t i = 0; i < length; ++i) {
            const uint16_t usage = K_A + suffix[i] - MODEL_A;
            tap_key(usage);
        }
        return consumed_tab;
    }

    bool wake = false;
    const uint8_t modifiers = usb_get_effective_modifiers();
    const uint8_t target = autocorrect_enabled ? studio_typing_target(0) : 0;
    if (key == K_SPC && autocorrect_enabled)
        try_correct(target, modifiers);

    taskENTER_CRITICAL();
    if (enabled || autocorrect_enabled) {
        if (correction_target != target)
            correction_boundary_known = false;
        correction_target = target;
        if (autocorrect_enabled && ((key >= K_A && key <= K_Z) || key == K_BSPC)) {
            repeatable_key = key;
            repeatable_pressed_at = xTaskGetTickCount();
        }
        if (key >= K_A && key <= K_Z && !modifiers) {
            append_symbol(MODEL_A + key - K_A);
            if (oneshot_has_active())
                correction_boundary_known = false;
            wake = enabled || correction_boundary_known;
        } else if (key == K_SPC && !modifiers) {
            if (context_length)
                append_symbol(MODEL_SPACE);
            correction_boundary_known = target && !oneshot_has_active();
        } else if (key == K_BSPC && !modifiers && context_length) {
            if (context[--context_length] == MODEL_SPACE)
                correction_boundary_known = false;
            wake = enabled || correction_boundary_known;
        } else {
            if (autocorrect_enabled && (key == K_ENT || key == K_KP_ENTER) && !modifiers)
                correction_boundary_known = target && !oneshot_has_active();
            else
                correction_boundary_known = false;
            context_length = 0;
        }
        invalidate();
    }
    taskEXIT_CRITICAL();
    if (wake && worker)
        xTaskNotifyGive(worker);
    return false;
}

static bool current(uint32_t request) {
    taskENTER_CRITICAL();
    const bool valid = request == revision;
    taskEXIT_CRITICAL();
    return valid;
}

static void completion_task(void *arg) {
    (void)arg;
    if (!ms_open(studio_completion_model)) {
        vTaskSuspend(NULL);
        return;
    }
    uint8_t cached[CONTEXT], length_cached = 0;
    float next[MS_SYMBOLS];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint8_t input[CONTEXT], length, word = 0;
        uint32_t request;
        bool complete_enabled, correct_enabled;
        taskENTER_CRITICAL();
        length = context_length;
        memcpy(input, context, length);
        request = revision;
        complete_enabled = enabled;
        correct_enabled = autocorrect_enabled && correction_boundary_known;
        taskEXIT_CRITICAL();

        while (word < length && input[length - 1 - word] >= MODEL_A)
            ++word;
        if (word < 2 || (!complete_enabled && !correct_enabled) || !current(request))
            continue;
        if (!ms_length())
            ms_step(MODEL_BOS, next);

        uint8_t prefix = 0;
        while (prefix < length && prefix < length_cached && cached[prefix] == input[prefix])
            ++prefix;
        // Replay the last input symbol to recover its scores even on a cache hit.
        if (prefix == length)
            --prefix;
        ms_truncate(1 + prefix);
        length_cached = prefix;
        while (length_cached < length && current(request)) {
            const uint8_t symbol = input[length_cached];
            ms_step(symbol, next);
            cached[length_cached++] = symbol;
        }
        if (length_cached != length || !current(request))
            continue;

        uint8_t suffix[SUFFIX], count = 0;
        bool complete = false;
        while (complete_enabled && count <= SUFFIX && current(request)) {
            uint8_t best = 0;
            for (uint8_t i = 1; i < MS_SYMBOLS; ++i)
                if (next[i] > next[best])
                    best = i;
            if (best < MODEL_A) {
                complete = best == MODEL_SPACE || (best > MODEL_SPACE && best < MODEL_A - 1) || best == 2;
                break;
            }
            if (count == SUFFIX)
                break;
            suffix[count++] = best;
            ms_step(best, next);
        }
        ms_truncate(1 + length_cached);
        taskENTER_CRITICAL();
        if (request == revision && complete) {
            memcpy(suggestion, suffix, count);
            suggestion_length = count;
        }
        taskEXIT_CRITICAL();

        if (correct_enabled && current(request)) {
            uint8_t replacement[STUDIO_TYPO_WORD_MAX];
            const uint8_t size = studio_typo_suggest(input, length, word, replacement, current, request);
            length_cached = ms_length() - 1U;
            taskENTER_CRITICAL();
            if (request == revision && size && autocorrect_enabled && correction_boundary_known) {
                memcpy(correction, replacement, size);
                correction_length = size;
                typed_length = word;
            }
            taskEXIT_CRITICAL();
        }
    }
}

static void completion_init(void) {
    static StaticTask_t tcb;
    static StackType_t stack[448];
    worker = xTaskCreateStatic(completion_task, "studio-complete", sizeof(stack) / sizeof(stack[0]), NULL,
                               tskIDLE_PRIORITY, stack, &tcb);
}

DMK_HOOK_SUBSCRIBER(studio_completion, .early_init = completion_init, .process_key = process_key,
                    .mouse_report = on_mouse_report);
