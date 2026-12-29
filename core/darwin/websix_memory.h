#ifndef WEBSIX_MEMORY_H
#define WEBSIX_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#define WEBSIX_MEMORY_MAX_SIZE UINT64_C(67108864)

typedef enum {
    WEBSIX_MEMORY_OK = 0,
    WEBSIX_MEMORY_INVALID,
    WEBSIX_MEMORY_LIMIT,
    WEBSIX_MEMORY_ACCESS,
    WEBSIX_MEMORY_SYSTEM
} websix_memory_status;

#ifdef __cplusplus
extern "C" {
#endif

websix_memory_status websix_memory_round_size(uint64_t size, uint64_t page_size, uint64_t *rounded);

#if defined(__APPLE__)
websix_memory_status websix_memory_allocate(uint64_t size, void **data, uint32_t *port, int32_t *kernel_error);
websix_memory_status websix_memory_map(uint32_t port, uint64_t size, int writable, int copy_on_write, void **data, int32_t *kernel_error);
websix_memory_status websix_memory_export(uint32_t parent, uint64_t size, int writable, uint32_t *port, int32_t *kernel_error);
websix_memory_status websix_memory_share(void *data, uint64_t size, int writable, uint32_t *port, int32_t *kernel_error);
websix_memory_status websix_memory_deallocate(void *data, uint64_t size, int32_t *kernel_error);
#endif

#ifdef __cplusplus
}
#endif
#endif
