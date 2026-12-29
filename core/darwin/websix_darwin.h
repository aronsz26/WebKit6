#ifndef WEBSIX_DARWIN_H
#define WEBSIX_DARWIN_H

#include "websix_clock.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

websix_clock_status websix_darwin_wall_us(uint64_t *result);
websix_clock_status websix_darwin_uptime_ns(uint64_t *result);
websix_clock_status websix_darwin_continuous_ns(uint64_t *result);
websix_clock_status websix_darwin_thread_cpu_us(uint64_t *result);
websix_clock_status websix_darwin_memory_bytes(size_t *result);
websix_clock_status websix_darwin_kernel_page_size(size_t *result);
int websix_darwin_random_bytes(void *buffer, size_t capacity);
void *websix_darwin_aligned_alloc(size_t alignment, size_t size);
int websix_darwin_open_temporary(char *path, size_t capacity);
int websix_darwin_image_uuid(const void *address, uint8_t *uuid, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
