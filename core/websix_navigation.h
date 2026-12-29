#ifndef WEBSIX_NAVIGATION_H
#define WEBSIX_NAVIGATION_H

#include "websix_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WEBSIX_NAVIGATION_ENTRIES 32
#define WEBSIX_NAVIGATION_REDIRECTS 20

typedef struct websix_navigation websix_navigation;

typedef enum {
    WEBSIX_NAV_IDLE,
    WEBSIX_NAV_PROVISIONAL,
    WEBSIX_NAV_COMMITTED,
    WEBSIX_NAV_FINISHED,
    WEBSIX_NAV_FAILED,
    WEBSIX_NAV_CANCELLED
} websix_navigation_phase;

typedef struct {
    uint64_t token;
    websix_navigation_phase phase;
    websix_status failure;
    uint32_t redirects;
    uint32_t entry_count;
    uint32_t current_index;
    int can_go_back;
    int can_go_forward;
    char pending_url[WEBSIX_URL_CAP];
    websix_record document;
} websix_navigation_snapshot;

/* one owner thread serializes all calls, including core callbacks */
websix_status websix_navigation_create(websix_navigation **out);
void websix_navigation_destroy(websix_navigation *navigation);
/* a successful begin invalidates the previous token; the caller cancels its core load */
websix_status websix_navigation_begin(websix_navigation *navigation, const char *url, uint64_t *token);
websix_status websix_navigation_traverse(websix_navigation *navigation, int direction, uint64_t *token);
websix_status websix_navigation_reload(websix_navigation *navigation, uint64_t *token);
websix_status websix_navigation_redirect(websix_navigation *navigation, uint64_t token, const char *url);
/* only an core document commit changes the back/forward list */
websix_status websix_navigation_commit(websix_navigation *navigation, uint64_t token,
                                     const char *url, const char *title, int64_t time_ms);
websix_status websix_navigation_finish(websix_navigation *navigation, uint64_t token);
websix_status websix_navigation_fail(websix_navigation *navigation, uint64_t token, websix_status reason);
websix_status websix_navigation_cancel(websix_navigation *navigation, uint64_t token);
/* fills the empty list of a new core with the addresses a tab was saved with, nothing is loaded */
websix_status websix_navigation_seed(websix_navigation *navigation, const char *const *urls, uint32_t count, uint32_t current);
/* begins the load of the entry that many places away, 0 is the current one */
websix_status websix_navigation_go(websix_navigation *navigation, int offset, uint64_t *token);
/* a page that adds an entry without a load (history.pushState, a link to a place on the page), the way forward ends */
websix_status websix_navigation_push(websix_navigation *navigation, const char *url, int64_t time_ms);
/* the page went to another entry of its own without a load */
websix_status websix_navigation_step(websix_navigation *navigation, int offset);
/* the document just committed was opened by the page before it, without a touch: that page only leads on */
void websix_navigation_led_on(websix_navigation *navigation);
/* a way back that ends on such a page goes on to the one before it, or the page would send the person forward again */
int websix_navigation_back_over(const websix_navigation *navigation, int offset);
/* the page changed the address of the entry it stands on */
websix_status websix_navigation_rename(websix_navigation *navigation, const char *url);
/* the address of an entry, NULL outside the list */
uint32_t websix_navigation_current(const websix_navigation *navigation);
const char *websix_navigation_entry(const websix_navigation *navigation, uint32_t index);
websix_status websix_navigation_read(const websix_navigation *navigation, websix_navigation_snapshot *out);

#ifdef __cplusplus
}
#endif
#endif
