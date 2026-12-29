#ifndef WEBSIX_HTTPCACHE_H
#define WEBSIX_HTTPCACHE_H

#include "websix_types.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a disk cache of http responses: one file per url, written atomically, bounded in total size. one cache
   belongs to one thread, the caller serializes calls. the body is stored decoded and the header block holds
   "Name: value\r\n" lines without Set-Cookie and transfer headers */

#define WEBSIX_HTTPCACHE_HEADERS_CAP 16384
#define WEBSIX_HTTPCACHE_BODY_CAP (4 * 1024 * 1024)

typedef struct websix_httpcache websix_httpcache;

typedef struct {
    char url[WEBSIX_URL_CAP];
    int status;
    /* when the response arrived, milliseconds since the epoch */
    int64_t response_ms;
    char *headers;
    size_t headers_length;
    uint8_t *body;
    size_t body_length;
} websix_cache_entry;

/* directory must exist, belong to the caller and have mode 0700 */
websix_status websix_httpcache_open(websix_httpcache **cache, const char *directory, uint64_t max_bytes);
/* the same in two steps. looking at every file takes a phone a fifth of a second, and only the limit needs it: the cache is open without, and is
   measured when there is time, from the thread that uses it */
websix_status websix_httpcache_open_unmeasured(websix_httpcache **cache, const char *directory, uint64_t max_bytes);
websix_status websix_httpcache_measure(websix_httpcache *cache);
void websix_httpcache_close(websix_httpcache *cache);
/* WEBSIX_NOT_FOUND when nothing is stored, WEBSIX_CORRUPT when the file was damaged and has been removed */
websix_status websix_httpcache_load(websix_httpcache *cache, const char *url, websix_cache_entry *entry);
websix_status websix_httpcache_store(websix_httpcache *cache, const websix_cache_entry *entry);
websix_status websix_httpcache_clear(websix_httpcache *cache);
void websix_cache_entry_release(websix_cache_entry *entry);

typedef struct {
    int storable;
    /* seconds a response may be used without asking the server, already reduced by its Age */
    int64_t lifetime_s;
    int has_validator;
} websix_cache_policy;

/* decides from a 200 response whether it is worth storing and for how long it stays fresh */
void websix_cache_policy_parse(int status, const char *headers, size_t length, websix_cache_policy *policy);

typedef enum {
    /* ordinary navigation and subresources */
    WEBSIX_CACHE_NORMAL,
    /* back and forward: any stored copy is shown */
    WEBSIX_CACHE_HISTORY,
    /* the caller asked for the network */
    WEBSIX_CACHE_RELOAD
} websix_cache_mode;

typedef enum {
    WEBSIX_CACHE_USE_NETWORK,
    WEBSIX_CACHE_USE_STORED,
    WEBSIX_CACHE_USE_VALIDATE
} websix_cache_decision;

websix_cache_decision websix_cache_decide(const websix_cache_entry *entry, websix_cache_mode mode, int64_t now_ms);

/* copies the value of a header from a stored block, 1 when found and it fits */
int websix_cache_header(const char *headers, size_t length, const char *name, char *value, size_t capacity);
/* IMF-fixdate such as "Sun, 06 Nov 1994 08:49:37 GMT", 1 when valid */
int websix_http_date(const char *text, size_t length, int64_t *epoch_ms);

/* bytes that may wait for the cache thread, the one response limit does not bound a queue of them. reserve
   runs on one thread and release on another */
typedef struct {
    size_t limit;
    size_t used;
} websix_byte_budget;

void websix_byte_budget_init(websix_byte_budget *budget, size_t limit);
/* 1 and the bytes are counted, 0 when they would pass the limit */
int websix_byte_budget_reserve(websix_byte_budget *budget, size_t bytes);
void websix_byte_budget_release(websix_byte_budget *budget, size_t bytes);

#ifdef __cplusplus
}
#endif
#endif
