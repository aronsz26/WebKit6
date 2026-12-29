#ifndef WEBSIX_CLOCK_H
#define WEBSIX_CLOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WEBSIX_CLOCK_OK = 0,
    WEBSIX_CLOCK_INVALID,
    WEBSIX_CLOCK_OVERFLOW,
    WEBSIX_CLOCK_RETRY,
    WEBSIX_CLOCK_SYSTEM
} websix_clock_status;

websix_clock_status websix_clock_ticks_to_ns(uint64_t ticks, uint32_t numer,
                                         uint32_t denom, uint64_t *nanoseconds);
websix_clock_status websix_clock_timeval_us(int64_t seconds, int64_t microseconds,
                                        uint64_t *result);
websix_clock_status websix_clock_elapsed_us(uint64_t wall, uint64_t boot_before,
                                        uint64_t boot_after, uint64_t *result);

#ifdef __cplusplus
}
#endif
#endif
