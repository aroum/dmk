#include <assert.h>
#include <stddef.h>

#include "studio_radio.h"

int main(void) {
    studio_radio_parser_t parser = {0};
    const uint8_t stream[] = {0x55, 0xFA, 0, 0xFA, 0xFA, 4, 4, 6, 5, 0xFA};
    for (size_t i = 0; i < sizeof(stream); ++i)
        assert(studio_radio_parse(&parser, stream[i]) == (i == sizeof(stream) - 1));
    assert(parser.used == 4 && parser.body[0] == 4 && parser.body[3] == 0xFA);

    assert(!studio_radio_parse(&parser, 0xFA));
    assert(!studio_radio_parse(&parser, STUDIO_RADIO_MAX_BODY));
    for (unsigned i = 0; i < STUDIO_RADIO_MAX_BODY; ++i)
        assert(studio_radio_parse(&parser, (uint8_t)i) == (i == STUDIO_RADIO_MAX_BODY - 1));
    assert(parser.used == STUDIO_RADIO_MAX_BODY);

    assert(studio_battery_centivolts(0) == 0);
    assert(studio_battery_centivolts(8 * 610) == 413);
    assert(studio_battery_centivolts(8 * 1023) == 692);
}
