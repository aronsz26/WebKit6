#ifndef WEBSIX_MACHO_H
#define WEBSIX_MACHO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WEBSIX_MACHO_COMMAND_LIMIT (1024u * 1024u)

typedef enum {
    WEBSIX_MACHO_OK = 0,
    WEBSIX_MACHO_INVALID,
    WEBSIX_MACHO_MALFORMED,
    WEBSIX_MACHO_NO_UUID
} websix_macho_status;

websix_macho_status websix_macho_image_size(const void *header, size_t length, size_t *result);
websix_macho_status websix_macho_uuid(const void *image, size_t length, uint8_t *uuid, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
