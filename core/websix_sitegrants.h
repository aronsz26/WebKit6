#ifndef WEBSIX_SITEGRANTS_H
#define WEBSIX_SITEGRANTS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* what the person decided for each site (origin or host) in a text file: a header line naming kind and
   version, then "key<TAB>granted" or "key<TAB>denied". another header is not read, so a changed format makes
   sites ask again. at most `limit` sites, a new one past it replaces the oldest decision */

typedef enum {
    WEBSIX_GRANT_NONE = 0,
    WEBSIX_GRANT_ALLOW = 1,
    WEBSIX_GRANT_DENY = 2
} websix_grant;

#define WEBSIX_GRANT_KEY_MAX 512

typedef struct websix_sitegrants websix_sitegrants;

/* header is copied, limit is at least 1. NULL when memory is out */
websix_sitegrants *websix_sitegrants_create(const char *header, size_t limit);
void websix_sitegrants_destroy(websix_sitegrants *grants);

websix_grant websix_sitegrants_get(const websix_sitegrants *grants, const char *key);
/* 0 stored, -1 for a key that cannot be kept (empty, too long, a control character) or a grant of NONE, -2 when memory is out */
int websix_sitegrants_set(websix_sitegrants *grants, const char *key, websix_grant grant);
/* 1 when the site was in the table */
int websix_sitegrants_remove(websix_sitegrants *grants, const char *key);
void websix_sitegrants_clear(websix_sitegrants *grants);

/* the sites in the order they were decided, oldest first */
size_t websix_sitegrants_count(const websix_sitegrants *grants);
const char *websix_sitegrants_key_at(const websix_sitegrants *grants, size_t index);
websix_grant websix_sitegrants_grant_at(const websix_sitegrants *grants, size_t index);

/* replaces the table with the file. a missing file or another header leaves it empty and returns 0, -1 is a
   failed read or memory that ran out */
int websix_sitegrants_load(websix_sitegrants *grants, const char *path);
/* written beside the file and renamed over it, so a crash in the middle keeps the old table. 0 or -1 */
int websix_sitegrants_save(const websix_sitegrants *grants, const char *path);

#ifdef __cplusplus
}
#endif
#endif
