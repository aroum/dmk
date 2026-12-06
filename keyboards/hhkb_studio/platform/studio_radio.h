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
