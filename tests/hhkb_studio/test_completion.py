"""Exercise the Studio Tab adapter with the actual packed model and stubbed RTOS."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
COMPLETION = ROOT / "keyboards/hhkb_studio/platform/completion"


class StudioCompletionTests(unittest.TestCase):
    def test_tab_passes_through_until_a_current_suggestion_is_ready(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            headers = {
                "FreeRTOS.h": """
#include <stdint.h>
#include <stddef.h>
typedef unsigned StackType_t;
typedef unsigned StaticTask_t;
typedef void *TaskHandle_t;
#define tskIDLE_PRIORITY 0
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)
""",
                "task.h": """
static unsigned wakes;
static void xTaskNotifyGive(TaskHandle_t task) { (void)task; ++wakes; }
static unsigned ulTaskNotifyTake(unsigned clear, unsigned delay);
static void vTaskSuspend(TaskHandle_t task) { (void)task; abort(); }
static TaskHandle_t xTaskCreateStatic(void (*entry)(void *), const char *name, unsigned depth,
                                    void *arg, unsigned priority, StackType_t *stack, StaticTask_t *tcb) {
    (void)entry; (void)name; (void)depth; (void)arg; (void)stack;
    assert(priority == tskIDLE_PRIORITY);
    return tcb;
}
""",
                "task_internal.h": """
#define TASK_PRIO_KEYBOARD 2
#define TASK_PRIO_MATRIX 3
#define TASK_PRIO_USBD 2
""",
                "hooks.h": '#define DMK_HOOK_SUBSCRIBER(name, ...)\n',
                "keys.h": """
#define K_A 4
#define K_Z 29
#define K_TAB 43
#define K_SPC 44
#define K_BSPC 42
""",
                "keyboard.h": "",
                "usb.h": "",
                "oneshot.h": "static bool oneshot_has_active(void) { return false; }",
            }
            for name, text in headers.items():
                (directory / name).write_text(text)
            weights = (COMPLETION / "student.bin").read_bytes()
            (directory / "weights.c").write_text(
                "const unsigned char studio_completion_model[] = {" +
                ",".join(str(byte) for byte in weights) + "};\n")
            harness = directory / "harness.c"
            harness.write_text(r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <setjmp.h>
#include <stdlib.h>
#include "model.h"

static jmp_buf exit_worker;
static unsigned wait_calls, model_calls, output_length;
static uint8_t modifiers;
static bool inject_tab;
static char output[16];

static bool process_key(uint32_t key, bool pressed);
static uint8_t usb_get_effective_modifiers(void) { return modifiers; }
static void keyboard_send_key(uint16_t key, bool pressed) {
    if (pressed) output[output_length++] = 'a' + key - 4;
}
static void observed_step(uint8_t symbol, float next[MS_SYMBOLS]) {
    ++model_calls;
    if (inject_tab && model_calls == 2) {
        assert(!process_key(43, true) && !process_key(43, false));
        assert(output_length == 0);
    }
    ms_step(symbol, next);
}
#define ms_step observed_step
#include "studio_completion.c"
#undef ms_step

static unsigned ulTaskNotifyTake(unsigned clear, unsigned delay) {
    (void)clear;
    (void)delay;
    if (wait_calls++) longjmp(exit_worker, 1);
    return wakes;
}
static void run_worker(void) {
    wait_calls = model_calls = 0;
    if (!setjmp(exit_worker)) completion_task(NULL);
}
static void type(const char *keys) {
    const unsigned steps_before = model_calls;
    for (; *keys; ++keys) {
        assert(!process_key(K_A + *keys - 'a', true));
        assert(!process_key(K_A + *keys - 'a', false));
    }
    assert(model_calls == steps_before);
}

int main(void) {
    completion_init();
    on_mouse_report(0, 0, 0, 0, 0);
    type("tomo");
    assert(!wakes && !process_key(K_TAB, true));

    studio_completion_set_enabled(true);
    type("tomo");
    assert(wakes == 4 && !process_key(K_TAB, true) && !process_key(K_TAB, false));
    type("tomo");
    run_worker();
    assert(model_calls > 1);
    assert(process_key(K_TAB, true) && process_key(K_TAB, false));
    assert(!strcmp(output, "rrow"));

    output_length = 0;
    studio_completion_set_enabled(true);
    type("tomo");
    inject_tab = true;
    run_worker();
    assert(!suggestion_length && !process_key(K_TAB, true));
    inject_tab = false;

    type("tomo");
    run_worker();
    modifiers = 2;
    assert(!process_key(K_TAB, true)); // Shift+Tab stays Shift+Tab.
    assert(!process_key(K_TAB, false));
    modifiers = 0;

    type("tomo");
    run_worker();
    on_mouse_report(1, 0, 0, 0, 0);
    assert(!process_key(K_TAB, true)); // Focus may have changed.
    assert(!output_length);
}
''')
            executable = directory / "test"
            subprocess.run([os.environ.get("CC", "clang"), "-std=c11", "-Wall", "-Wextra",
                            "-Werror", "-I", str(directory), "-I", str(COMPLETION),
                            str(harness), str(COMPLETION / "model.c"),
                            str(directory / "weights.c"), "-lm", "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)
