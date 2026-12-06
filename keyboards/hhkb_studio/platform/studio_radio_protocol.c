#include "studio_radio.h"

bool studio_radio_parse(studio_radio_parser_t *parser, uint8_t byte) {
    if (parser->expected) {
        parser->body[parser->used++] = byte;
        if (parser->used == parser->expected) {
            parser->expected = 0;
            return true;
        }
    } else if (parser->sync && byte && byte <= STUDIO_RADIO_MAX_BODY) {
        parser->sync = false;
        parser->used = 0;
        parser->expected = byte;
    } else {
        parser->sync = byte == 0xFA;
    }
    return false;
}

uint16_t studio_battery_centivolts(unsigned trimmed_sum) {
    // Eight 10-bit samples after trimming. Stock uses 1.81 V × 3.831.
    return (uint16_t)((trimmed_sum * 693U + 4096U) / 8192U);
}
