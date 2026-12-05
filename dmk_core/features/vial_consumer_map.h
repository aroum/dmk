#ifndef DMK_VIAL_CONSUMER_MAP_H
#define DMK_VIAL_CONSUMER_MAP_H

#include <stdint.h>

// VIA 0x00A8..0x00BE <-> consumer-page usage. One table serves both
// directions, replacing two mirrored 23-case switches.
static const uint16_t via_consumer_usage[] = {
    0xE2,  // 0x00A8 KC_AUDIO_MUTE
    0xE9,  // 0x00A9 KC_AUDIO_VOL_UP
    0xEA,  // 0x00AA KC_AUDIO_VOL_DOWN
    0xB5,  // 0x00AB KC_MEDIA_NEXT_TRACK
    0xB6,  // 0x00AC KC_MEDIA_PREV_TRACK
    0xB7,  // 0x00AD KC_MEDIA_STOP
    0xCD,  // 0x00AE KC_MEDIA_PLAY_PAUSE
    0x183, // 0x00AF KC_MEDIA_SELECT
    0xB8,  // 0x00B0 KC_MEDIA_EJECT
    0x18A, // 0x00B1 KC_MAIL
    0x192, // 0x00B2 KC_CALCULATOR
    0x194, // 0x00B3 KC_MY_COMPUTER
    0x221, // 0x00B4 KC_WWW_SEARCH
    0x223, // 0x00B5 KC_WWW_HOME
    0x224, // 0x00B6 KC_WWW_BACK
    0x225, // 0x00B7 KC_WWW_FORWARD
    0x226, // 0x00B8 KC_WWW_STOP
    0x227, // 0x00B9 KC_WWW_REFRESH
    0x22A, // 0x00BA KC_WWW_FAVORITES
    0xB3,  // 0x00BB KC_MEDIA_FAST_FORWARD
    0xB4,  // 0x00BC KC_MEDIA_REWIND
    0x6F,  // 0x00BD KC_BRIGHTNESS_UP
    0x70,  // 0x00BE KC_BRIGHTNESS_DOWN
};

#define VIA_CONSUMER_FIRST 0x00A8
#define VIA_CONSUMER_COUNT (sizeof(via_consumer_usage) / sizeof(via_consumer_usage[0]))

#endif
