#ifndef NIZKOTENO_TIMING_H
#define NIZKOTENO_TIMING_H

#include <stdbool.h>
#include <stdint.h>

uint32_t nizkoteno_timing_begin(bool space, const char *status, bool search_ready, uint32_t search_us,
                                uint32_t wait_us);
void nizkoteno_timing_end(uint32_t id);

#endif
