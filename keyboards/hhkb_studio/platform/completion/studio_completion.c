#include "studio_completion.h"

#include "FreeRTOS.h"
#include "hooks.h"
#include "keyboard.h"
#include "keys.h"
#include "model.h"
#include "oneshot.h"
#include "task.h"
#include "task_internal.h"
#include "usb.h"

#include <stdint.h>
#include <string.h>

enum {
    CONTEXT = 40,
    SUFFIX = 8,
    MODEL_BOS = 1,
    MODEL_SPACE = 9,
    MODEL_A = 17,
};

_Static_assert(CONTEXT + SUFFIX + 1 <= MS_CONTEXT, "Completion must fit the model context");
_Static_assert(TASK_PRIO_KEYBOARD > tskIDLE_PRIORITY && TASK_PRIO_MATRIX > tskIDLE_PRIORITY &&
               TASK_PRIO_USBD > tskIDLE_PRIORITY, "Input tasks must preempt inference");

extern const uint8_t studio_completion_model[];

static TaskHandle_t worker;
static volatile bool enabled;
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
}

void studio_completion_set_enabled(bool value) {
    taskENTER_CRITICAL();
    enabled = value;
    context_length = 0;
    invalidate();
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

static bool process_key(uint32_t key, bool pressed) {
    if (key == K_TAB && !pressed) {
        const bool consumed = consumed_tab;
        consumed_tab = false;
        return consumed;
    }
    if (!enabled || !pressed)
        return false;
    if (key == K_TAB) {
        uint8_t suffix[SUFFIX], length = 0;
        taskENTER_CRITICAL();
        if (enabled && !usb_get_effective_modifiers() && !oneshot_has_active()) {
            length = suggestion_length;
            memcpy(suffix, suggestion, length);
            for (uint8_t i = 0; i < length; ++i)
                append_symbol(suffix[i]);
        }
        if (!length)
            context_length = 0;
        invalidate();
        taskEXIT_CRITICAL();

        consumed_tab = length != 0;
        for (uint8_t i = 0; i < length; ++i) {
            const uint16_t usage = K_A + suffix[i] - MODEL_A;
            keyboard_send_key(usage, true);
            keyboard_send_key(usage, false);
        }
        return consumed_tab;
    }

    bool wake = false;
    const uint8_t modifiers = usb_get_effective_modifiers();
    taskENTER_CRITICAL();
    if (enabled) {
        if (key >= K_A && key <= K_Z && !modifiers) {
            append_symbol(MODEL_A + key - K_A);
            wake = true;
        } else if (key == K_SPC && !modifiers && context_length) {
            append_symbol(MODEL_SPACE);
        } else if (key == K_BSPC && !modifiers && context_length) {
            --context_length;
            wake = true;
        } else {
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
        taskENTER_CRITICAL();
        length = context_length;
        memcpy(input, context, length);
        request = revision;
        taskEXIT_CRITICAL();

        while (word < length && input[length - 1 - word] >= MODEL_A)
            ++word;
        if (word < 2 || !current(request))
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
        while (count <= SUFFIX && current(request)) {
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
    }
}

static void completion_init(void) {
    static StaticTask_t tcb;
    static StackType_t stack[384];
    worker = xTaskCreateStatic(completion_task, "studio-complete", sizeof(stack) / sizeof(stack[0]),
                               NULL, tskIDLE_PRIORITY, stack, &tcb);
}

DMK_HOOK_SUBSCRIBER(studio_completion, .early_init = completion_init, .process_key = process_key,
                    .mouse_report = on_mouse_report);
