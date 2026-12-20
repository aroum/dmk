#pragma once

#include "tusb_config.h"

#ifdef MIDI_USB
#undef CFG_TUD_MIDI
#define CFG_TUD_MIDI 1
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 64
#endif
