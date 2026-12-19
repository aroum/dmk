#pragma once

#include <stdbool.h>
#include <stdint.h>

#define STUDIO_RADIO_MAX_BODY 64

typedef struct {
    uint8_t expected;
    uint8_t used;
    bool sync;
    uint8_t body[STUDIO_RADIO_MAX_BODY];
} studio_radio_parser_t;

bool studio_radio_parse(studio_radio_parser_t *parser, uint8_t byte);
void studio_radio_start(void);
bool studio_radio_hid(uint8_t type, const uint8_t *payload, uint8_t size);
bool studio_vbus_present(void);
void studio_battery_init(void);
uint16_t studio_battery_measure(void);
uint16_t studio_battery_centivolts(unsigned trimmed_sum);

// USB/Bluetooth policy and last-profile persistence (Studio settings only).
bool studio_radio_usb_enabled(void);
#ifdef STUDIO_LANGUAGE_MODEL
uint8_t studio_radio_typing_target(unsigned report_count);
#endif
bool studio_radio_profile_action(uint8_t slot, bool pair);
uint8_t studio_radio_selected_profile(void);
uint8_t studio_radio_connected_profile(void);
uint8_t studio_radio_last_slot(void);
void studio_radio_save_slot(uint8_t slot);

#ifdef STUDIO_RADIO_DIAGNOSTICS
// Read-only VIA channel 0 / ID 72, available only in diagnostic builds.
void studio_radio_diagnostics(const uint8_t *request, uint8_t *response);
#endif
