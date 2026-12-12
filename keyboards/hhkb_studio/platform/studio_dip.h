#pragma once

#include <stdint.h>

// Scan stock row 6 (PA15) for the six matrix-wired DIP switches (active-low).
// Returns a 15-bit mask into `mask`: bit N is set when column N is closed.
// Row 6 is not part of the DMK matrix, so it is scanned explicitly.
void studio_dip_scan(uint16_t *mask);
