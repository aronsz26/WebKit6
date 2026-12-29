#ifndef WEBSIX_FONT_UNPACK_H
#define WEBSIX_FONT_UNPACK_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// the plain font inside a woff or woff2 file, to be freed by the caller. NULL when the file is no such font
void *websix_font_unpack(const void *data, size_t size, size_t *unpacked);
#ifdef __cplusplus
}
#endif
#endif
