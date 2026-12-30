#include "FreeRTOS.h"
#include "config.h"
#include "flash_journal.h"
#include "flash_storage.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hooks.h"
#include "keys.h"
#include "model.h"
#ifdef NIZKOTENO_NEURAL_MODEL
#include "s1_rank.h"
#endif
#include "nizkoteno_timing.h"
#include "oneshot.h"
#include "pico/critical_section.h"
#include "pico/multicore.h"
#include "pico/platform.h"
#include "pico/time.h"
#include "task.h"
#include "usb.h"
#include "vial.h"

#include <string.h>

enum { COMPLETE = 1, CORRECT = 2, TIMING_CONTROL = 3, MODEL_CHANNEL = 4, WAIT_US = 20000, QUEUE_SIZE = 32 };
enum { KEY_EVENT, MOD_EVENT, MODIFIED_EVENT };
enum { SHIFT_MASK = MOD_LSHIFT | MOD_RSHIFT };

typedef struct {
    uint16_t key;
    uint8_t mods;
    uint8_t kind;
    bool pressed;
} Event;

static critical_section_t mail_lock;
static ModelInput mailbox;
static ModelOutput answer;
static ModelTiming answer_timing;
static bool answer_profiled;
#ifdef NIZKOTENO_NEURAL_MODEL
enum { DICTIONARY_ANSWER, NEURAL_ANSWER, FULL_COMPLETION_ANSWER };
static uint8_t answer_stage;
#endif
static volatile bool timing_enabled;
static uint32_t submitted, answered;
static volatile uint8_t options;
static volatile bool settings_save_pending;

enum { MODEL_SETTINGS_VERSION = 1, MODEL_SETTINGS_BANK0 = 11, MODEL_SETTINGS_BANK1 = 12 };
_Static_assert(MODEL_SETTINGS_BANK0 > DMK_FLASH_SECTOR_VIAL_BANK1 &&
                   MODEL_SETTINGS_BANK1 == MODEL_SETTINGS_BANK0 + 1 &&
                   MODEL_SETTINGS_BANK1 <= DMK_FLASH_RESERVED_SECTORS,
               "Model settings overlap another flash region");

typedef struct {
    uint8_t version;
    uint8_t options;
} ModelSettings;

static uint32_t settings_offset(unsigned bank) {
    return DMK_FLASH_OFFSET(bank ? MODEL_SETTINGS_BANK1 : MODEL_SETTINGS_BANK0);
}

static bool settings_erase(unsigned bank) {
    uint32_t interrupts = save_and_disable_interrupts();
    flash_range_erase(settings_offset(bank), FLASH_SECTOR_SIZE);
    restore_interrupts(interrupts);
    return true;
}

static bool settings_program(unsigned bank, size_t offset, const uint8_t *page) {
    uint32_t interrupts = save_and_disable_interrupts();
    flash_range_program(settings_offset(bank) + offset, page, FLASH_PAGE_SIZE);
    restore_interrupts(interrupts);
    return true;
}

static dmk_journal_t settings_journal(void) {
    return (dmk_journal_t){
        .bank = {(const uint8_t *)(XIP_BASE + settings_offset(0)), (const uint8_t *)(XIP_BASE + settings_offset(1))},
        .bank_size = FLASH_SECTOR_SIZE,
        .erase = settings_erase,
        .program = settings_program,
    };
}

static void settings_load(void) {
    dmk_journal_t journal = settings_journal();
    dmk_journal_record_t record = dmk_journal_latest(&journal, sizeof(ModelSettings));
    if (record.data) {
        ModelSettings stored;
        memcpy(&stored, record.data, sizeof(stored));
        if (stored.version == MODEL_SETTINGS_VERSION)
            options = stored.options & (COMPLETE | CORRECT);
    }
}

static void settings_save(void) {
    if (!settings_save_pending)
        return;

    taskENTER_CRITICAL();
    settings_save_pending = false;
    ModelSettings snapshot = {MODEL_SETTINGS_VERSION, options};
    taskEXIT_CRITICAL();

    dmk_journal_t journal = settings_journal();
    if (!dmk_journal_save(&journal, &snapshot, sizeof(snapshot)))
        settings_save_pending = true;
}
static volatile bool worker_ready, caps_lock, external_input;
static TaskHandle_t keyboard_owner;

static ModelInput input;
static uint8_t mode, pending, swallowed_release, held_keys;
static bool skip_word, title_case;
static uint64_t deadline, last_keydown;
static bool pending_profiled;
static Event queue[QUEUE_SIZE];
static unsigned read_index, queued;

void __real_usb_process_key(uint16_t key, bool pressed);
void __real_usb_process_modifiers(uint8_t mods, bool pressed);
void __real_usb_process_key_with_modifiers(uint8_t mods, uint8_t key, bool pressed);
void __real_flash_range_erase(uint32_t offset, size_t count);
void __real_flash_range_program(uint32_t offset, const uint8_t *data, size_t count);

static void publish_answer(uint32_t generation, const ModelOutput *result, const ModelTiming *timing, bool profile,
                           uint8_t stage) {
    critical_section_enter_blocking(&mail_lock);
    if (submitted == generation) {
        answer = *result;
        answer_timing = *timing;
        answer_profiled = profile;
        answered = generation;
#ifdef NIZKOTENO_NEURAL_MODEL
        answer_stage = stage;
#else
        (void)stage;
#endif
    }
    critical_section_exit(&mail_lock);
}

#ifdef NIZKOTENO_NEURAL_MODEL
static bool still_current(void *context) {
    uint32_t generation = *(const uint32_t *)context;
    critical_section_enter_blocking(&mail_lock);
    bool current = generation == submitted;
    critical_section_exit(&mail_lock);
    return current;
}
#endif

static void worker(void) {
    multicore_lockout_victim_init();
    worker_ready = true;
    __sev();
#ifdef NIZKOTENO_NEURAL_MODEL
    nizkoteno_neural_init();
#endif
    uint32_t seen = 0;
    for (;;) {
        critical_section_enter_blocking(&mail_lock);
        uint32_t generation = submitted;
        ModelInput request = mailbox;
        critical_section_exit(&mail_lock);
        if (generation == seen) {
            __wfe();
            continue;
        }
        seen = generation;
        ModelOutput result = {0};
        ModelTiming timing = {0};
        bool has_search = request.complete || request.correct;
        bool profile = has_search && timing_enabled;
        if (profile)
            nizkoteno_predict_timed(&request, &result, &timing, time_us_32);
        else if (has_search)
            nizkoteno_predict(&request, &result);
        publish_answer(generation, &result, &timing, profile, 0);
#ifdef NIZKOTENO_NEURAL_MODEL
        // Text input can use the dictionary while the neural model computes. Never let an
        // old prediction monopolize core 1 after the typed text changes.
        if (has_search && still_current(&generation)) {
            if (request.text[0] && request.text[1]) {
                if (nizkoteno_predict_neural(&request, &result, profile ? &timing : NULL, time_us_32, still_current,
                                             &generation)) {
                    publish_answer(generation, &result, &timing, profile, NEURAL_ANSWER);
#ifdef NIZKOTENO_S1_FULL_COMPLETION
                    uint32_t started = profile ? time_us_32() : 0;
                    if (still_current(&generation) &&
                        nizkoteno_rerank_completion(&request, &result, still_current, &generation)) {
                        if (profile)
                            timing.complete_us += time_us_32() - started;
                        publish_answer(generation, &result, &timing, profile, FULL_COMPLETION_ANSWER);
                    }
#endif
                }
            } else {
                nizkoteno_neural_prepare(&request, still_current, &generation);
            }
        }
#endif
    }
}

void keyboard_platform_init(void) {
    settings_load();
    keyboard_owner = xTaskGetCurrentTaskHandle();
    critical_section_init(&mail_lock);
    multicore_launch_core1(worker);
    while (!worker_ready)
        __wfe();
}

// DMK's RP2040 settings writer masks interrupts on core 0. Park the
// inference core in the SDK's SRAM handler before disabling XIP.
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

static void submit(void) {
    input.complete = (mode & COMPLETE) && !skip_word;
    input.correct = (mode & CORRECT) && !skip_word;
    critical_section_enter_blocking(&mail_lock);
    mailbox = input;
    ++submitted;
    critical_section_exit(&mail_lock);
    __sev();
}

static void reset_context(bool skip) {
    input = (ModelInput){0};
    skip_word = skip;
    title_case = false;
    submit();
}

static void send_event(Event event) {
    if (event.kind == MOD_EVENT) {
        __real_usb_process_modifiers(event.mods, event.pressed);
    } else if (event.kind == MODIFIED_EVENT) {
        __real_usb_process_key_with_modifiers(event.mods, (uint8_t)event.key, event.pressed);
    } else {
        __real_usb_process_key(event.key, event.pressed);
    }
}

static void tap(uint8_t key) {
    __real_usb_process_key(key, true);
    __real_usb_process_key(key, false);
}

static void apply_result(const uint8_t *word, bool correct) {
    unsigned len = strlen((const char *)input.text);
    unsigned prefix = len;
    if (correct) {
        prefix = 0;
        while (prefix < len && input.text[prefix] == word[prefix])
            ++prefix;
        for (unsigned i = prefix; i < len; ++i)
            tap(K_BSPC);
    }
    for (unsigned i = prefix; word[i]; ++i) {
        uint8_t key = nizkoteno_hid(word[i]);
        if (i == 0 && title_case) {
            __real_usb_process_key_with_modifiers(MOD_LSHIFT, key, true);
            __real_usb_process_key_with_modifiers(MOD_LSHIFT, key, false);
        } else {
            tap(key);
        }
    }
    memcpy(input.text, word, sizeof(input.text));
}

static void close_word(void) {
    memcpy(input.previous, input.text, sizeof(input.previous));
    input.text[0] = 0;
    skip_word = false;
    title_case = false;
    submit();
}

static bool finish_pending(bool force) {
    ModelOutput result;
    critical_section_enter_blocking(&mail_lock);
    bool ready = answered == submitted;
    result = answer;
    ModelTiming timing = answer_timing;
    bool search_ready = ready && answer_profiled;
#ifdef NIZKOTENO_NEURAL_MODEL
    uint8_t stage = ready ? answer_stage : DICTIONARY_ANSWER;
#endif
    critical_section_exit(&mail_lock);
    uint64_t now = time_us_64();
    bool expired = now >= deadline;
    if (!ready && !force && !expired)
        return false;

    uint8_t trigger = pending;
    pending = 0;
    bool correct = trigger == K_SPC;
    const uint8_t *word = correct ? result.correction : result.completion;
    bool apply = ready && !force && !expired && word[0];
    uint32_t sample = 0;
    if (pending_profiled) {
        const char *status = apply ? "applied" : force ? "canceled" : expired ? "timeout" : "no_match";
#ifdef NIZKOTENO_NEURAL_MODEL
        if (stage != DICTIONARY_ANSWER && !force && !expired) {
#ifdef NIZKOTENO_RUSSIAN_S2
            status = apply ? "s2_applied" : "s2_no_match";
#else
            if (stage == FULL_COMPLETION_ANSWER && !correct)
                status = "s1_full_applied";
            else
                status = apply ? "s1_applied" : "s1_no_match";
#endif
        }
#endif
        sample = nizkoteno_timing_begin(correct, status, search_ready, correct ? timing.correct_us : timing.complete_us,
                                        (uint32_t)(now - (deadline - WAIT_US)));
    }
    if (apply) {
        apply_result(word, correct);
        if (correct)
            tap(K_SPC);
        swallowed_release = trigger;
    } else {
        send_event((Event){.key = trigger, .pressed = true});
        if (!held_keys)
            last_keydown = time_us_64();
        ++held_keys;
    }
    nizkoteno_timing_end(sample);
    if (correct)
        close_word();
    else if (apply)
        submit();
    else
        reset_context(true);
    return true;
}

static void process_event(Event event) {
    uint16_t key = event.key;
    if (event.kind == MOD_EVENT || (key >= 0xe0 && key <= 0xe7)) {
        send_event(event);
        return;
    }
    if (!event.pressed) {
        if (event.kind == KEY_EVENT && key == swallowed_release) {
            swallowed_release = 0;
            return;
        }
        if (key && key < 0xe0 && held_keys) {
            --held_keys;
            // A long press may have repeated on the host without new HID transitions.
            if (mode && time_us_64() - last_keydown >= 150000)
                reset_context(true);
        }
        send_event(event);
        return;
    }

    uint8_t mods = usb_get_effective_modifiers() | event.mods;
    unsigned needed = key == K_TAB ? COMPLETE : key == K_SPC ? CORRECT : 0;
    unsigned len = strlen((const char *)input.text);
    if (event.kind == KEY_EVENT && !mods && !held_keys && !caps_lock && !skip_word && (mode & needed) &&
        len >= (needed == COMPLETE ? 2u : 4u)) {
        pending = (uint8_t)key;
        pending_profiled = timing_enabled;
        deadline = time_us_64() + WAIT_US;
        finish_pending(false);
        return;
    }

    send_event(event);
    if (key && key < 0xe0 && held_keys < UINT8_MAX) {
        if (!held_keys)
            last_keydown = time_us_64();
        ++held_keys;
    }
    if (!mode || !key)
        return;

    uint8_t letter = key < 0xe0 ? nizkoteno_letter((uint8_t)key) : 0;
    if (letter && !(mods & ~SHIFT_MASK)) {
        if (caps_lock || (mods && len) || len == MODEL_WORD_MAX) {
            reset_context(true);
        } else if (!skip_word) {
            if (len == 0)
                title_case = mods != 0;
            input.text[len] = letter;
            input.text[len + 1] = 0;
            submit();
        }
    } else if (key == K_BSPC && !mods && len && !skip_word) {
        input.text[len - 1] = 0;
        submit();
    } else if (key == K_SPC && !mods) {
        close_word();
    } else {
        reset_context(key != K_ENT && key != K_ESC);
    }
}

static void service(bool force) {
    while (!pending || finish_pending(force)) {
        if (!queued)
            break;
        Event event = queue[read_index];
        read_index = (read_index + 1) % QUEUE_SIZE;
        --queued;
        process_event(event);
    }
}

static void route(Event event) {
    if (!keyboard_owner || xTaskGetCurrentTaskHandle() != keyboard_owner) {
        external_input = true;
        send_event(event);
        return;
    }
    if (mode != options || external_input) {
        mode = options;
        external_input = false;
        service(true);
        reset_context(true);
    }
    if (queued == QUEUE_SIZE)
        service(true);
    queue[(read_index + queued) % QUEUE_SIZE] = event;
    ++queued;
    service(false);
}

void keyboard_platform_tick(TickType_t now) {
    (void)now;
    settings_save();
    if (mode != options || external_input) {
        bool interrupted = external_input;
        mode = options;
        external_input = false;
        service(true);
        reset_context(interrupted);
    }
    service(false);
}

TickType_t keyboard_platform_timeout(void) {
    return pending ? 1 : portMAX_DELAY;
}

void __wrap_usb_process_key(uint16_t key, bool pressed) {
    route((Event){.key = key, .pressed = pressed});
}

void __wrap_usb_process_modifiers(uint8_t mods, bool pressed) {
    route((Event){.mods = mods, .kind = MOD_EVENT, .pressed = pressed});
}

void __wrap_usb_process_key_with_modifiers(uint8_t mods, uint8_t key, bool pressed) {
    route((Event){.key = key, .mods = mods, .kind = MODIFIED_EVENT, .pressed = pressed});
}

void nizkoteno_chord_tap(uint8_t key, uint8_t mods) {
    if (!key)
        return;
    oneshot_on_key_press(key);
    Event event = {.key = key, .mods = mods, .kind = mods ? MODIFIED_EVENT : KEY_EVENT, .pressed = true};
    route(event);
    event.pressed = false;
    route(event);
    oneshot_on_key_release();
}

static void update_caps(uint8_t leds) {
    caps_lock = (leds & 2u) != 0;
    external_input = true;
}

DMK_HOOK_SUBSCRIBER(nizkoteno_model_hooks, .hid_led_change = update_caps);

bool via_to_keycode_kb(uint32_t key, uint16_t *out) {
    if (key != PNCATEHO_DISABLED)
        return false;
    *out = 0x0000;
    return true;
}

bool via_from_keycode_kb(uint16_t key, uint32_t *out) {
    if (key != 0x0000)
        return false;
    *out = PNCATEHO_DISABLED;
    return true;
}

bool nizkoteno_model_via(const uint8_t *request, uint8_t *response) {
    if (request[1] != MODEL_CHANNEL)
        return false;
    if (request[0] == 9) {
        settings_save_pending = true;
        return true;
    }
    uint8_t bit = request[2];
    if (bit == TIMING_CONTROL) {
        if (request[0] == 7) {
            timing_enabled = request[3] != 0;
            return true;
        }
        if (request[0] == 8) {
            response[3] = timing_enabled;
            return true;
        }
        return false;
    }
    if (bit != COMPLETE && bit != CORRECT)
        return false;
    if (request[0] == 7) {
        options = request[3] ? options | bit : options & (uint8_t)~bit;
        return true;
    }
    if (request[0] == 8) {
        response[3] = (options & bit) != 0;
        return true;
    }
    return false;
}
