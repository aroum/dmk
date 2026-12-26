#include "FreeRTOS.h"
#include "dmk_fmt.h"
#include "hooks.h"
#include "nizkoteno_timing.h"
#include "pico/time.h"
#include "task.h"
#include "usb_descriptors.h"

enum { SAMPLE_COUNT = 8, HID_TIMEOUT_US = 1000000 };

typedef struct {
    uint32_t id;
    const char *status;
    uint32_t started, search_us, wait_us, hid_us;
    unsigned reports, pending;
    bool space, search_ready, closed, failed;
} TimingSample;

static TimingSample samples[SAMPLE_COUNT];
static uint32_t sequence;
static volatile uint32_t active;
static TaskHandle_t producer;

static TimingSample *find_sample(uint32_t id) {
    for (unsigned i = 0; i < SAMPLE_COUNT; ++i)
        if (samples[i].id == id)
            return &samples[i];
    return NULL;
}

uint32_t nizkoteno_timing_begin(bool space, const char *status, bool search_ready, uint32_t search_us,
                                uint32_t wait_us) {
    taskENTER_CRITICAL();
    TimingSample *sample = find_sample(0);
    if (sample) {
        if (++sequence == 0)
            ++sequence;
        *sample = (TimingSample){.id = sequence,
                                 .status = status,
                                 .started = time_us_32(),
                                 .search_us = search_us,
                                 .wait_us = wait_us,
                                 .space = space,
                                 .search_ready = search_ready};
        active = sequence;
        producer = xTaskGetCurrentTaskHandle();
    }
    uint32_t id = active;
    taskEXIT_CRITICAL();
    return id;
}

void nizkoteno_timing_end(uint32_t id) {
    if (!id)
        return;
    taskENTER_CRITICAL();
    TimingSample *sample = find_sample(id);
    if (sample)
        sample->closed = true;
    active = 0;
    taskEXIT_CRITICAL();
}

static uint32_t nizkoteno_timing_track_report(void) {
    if (!active)
        return 0;
    taskENTER_CRITICAL();
    uint32_t id = active && xTaskGetCurrentTaskHandle() == producer ? active : 0;
    if (id) {
        TimingSample *sample = find_sample(id);
        ++sample->reports;
        ++sample->pending;
    }
    taskEXIT_CRITICAL();
    return id;
}

static void nizkoteno_timing_report_done(uint32_t id, bool sent) {
    if (!id)
        return;
    taskENTER_CRITICAL();
    TimingSample *sample = find_sample(id);
    if (sample && sample->pending) {
        --sample->pending;
        sample->failed |= !sent;
        if (sent)
            sample->hid_us = time_us_32() - sample->started;
    }
    taskEXIT_CRITICAL();
}

static void nizkoteno_timing_usb_reset(void) {
    taskENTER_CRITICAL();
    for (unsigned i = 0; i < SAMPLE_COUNT; ++i) {
        if (samples[i].id && samples[i].pending) {
            samples[i].pending = 0;
            samples[i].failed = true;
        }
    }
    taskEXIT_CRITICAL();
}

static void nizkoteno_timing_flush(void) {
    TimingSample sample = {0};
    taskENTER_CRITICAL();
    for (unsigned i = 0; i < SAMPLE_COUNT; ++i) {
        if (samples[i].id && samples[i].closed &&
            (!samples[i].pending || time_us_32() - samples[i].started >= HID_TIMEOUT_US)) {
            sample = samples[i];
            samples[i].id = 0;
            break;
        }
    }
    taskEXIT_CRITICAL();

    if (!sample.id)
        return;
    char search[12] = "-", hid[12] = "-";
    bool sent = sample.reports && !sample.failed && !sample.pending;
    if (sample.search_ready)
        dmk_snprintf(search, sizeof(search), "%lu", (unsigned long)sample.search_us);
    if (sent)
        dmk_snprintf(hid, sizeof(hid), "%lu", (unsigned long)sample.hid_us);
    debug_console_printf("[LM] %s %s search_us=%s wait_us=%lu hid_us=%s reports=%u usb=%s\r\n",
                         sample.space ? "Space" : "Tab", sample.status, search, (unsigned long)sample.wait_us, hid,
                         sample.reports,
                         sent             ? "ok"
                         : sample.reports ? "incomplete"
                                          : "none");
}


DMK_HOOK_SUBSCRIBER(nizkoteno_usb_timing_hooks,
                    .usb_keyboard_track = nizkoteno_timing_track_report,
                    .usb_keyboard_done = nizkoteno_timing_report_done,
                    .usb_keyboard_reset = nizkoteno_timing_usb_reset,
                    .usb_console_poll = nizkoteno_timing_flush);
