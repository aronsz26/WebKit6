#ifndef WEBSIX_TYPES_H
#define WEBSIX_TYPES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WEBSIX_URL_CAP 4096
#define WEBSIX_TITLE_CAP 512

typedef enum {
    WEBSIX_OK = 0,
    WEBSIX_INVALID,
    WEBSIX_LIMIT,
    WEBSIX_NOMEM,
    WEBSIX_NOT_FOUND,
    WEBSIX_STALE,
    WEBSIX_STATE,
    WEBSIX_BUSY,
    WEBSIX_IO,
    WEBSIX_STORAGE,
    WEBSIX_CORRUPT,
    WEBSIX_SCHEMA
} websix_status;

typedef struct {
    char url[WEBSIX_URL_CAP];
    char title[WEBSIX_TITLE_CAP];
    int64_t time_ms;
    int64_t visits;
} websix_record;

const char *websix_status_string(websix_status status);
/* text checks bound storage; WebKit owns URL parsing and origin decisions */
websix_status websix_text_check(const char *text, size_t capacity, int allow_empty);
websix_status websix_url_text_check(const char *url);

#ifdef __cplusplus
}
#endif
#endif
