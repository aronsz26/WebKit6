#include "websix_navigation.h"

#include <stdlib.h>
#include <string.h>

struct websix_navigation {
    uint64_t token;
    websix_navigation_phase phase;
    websix_status failure;
    uint32_t redirects;
    uint32_t count;
    uint32_t current;
    uint32_t target;
    int replace;
    char pending_url[WEBSIX_URL_CAP];
    websix_record *entries[WEBSIX_NAVIGATION_ENTRIES];
    unsigned char leads_on[WEBSIX_NAVIGATION_ENTRIES];
};

websix_status websix_navigation_create(websix_navigation **out) {
    if (!out) return WEBSIX_INVALID;
    *out = calloc(1, sizeof **out);
    return *out ? WEBSIX_OK : WEBSIX_NOMEM;
}

void websix_navigation_destroy(websix_navigation *navigation) {
    uint32_t i;
    if (!navigation) return;
    for (i = 0; i < navigation->count; ++i) free(navigation->entries[i]);
    free(navigation);
}

static websix_status begin(websix_navigation *navigation, const char *url,
                          int replace, uint32_t target, uint64_t *token) {
    websix_status status;
    if (token) *token = 0;
    if (!navigation || !token) return WEBSIX_INVALID;
    status = websix_url_text_check(url);
    if (status != WEBSIX_OK) return status;
    if (navigation->token == UINT64_MAX) return WEBSIX_LIMIT;
    ++navigation->token;
    navigation->phase = WEBSIX_NAV_PROVISIONAL;
    navigation->failure = WEBSIX_OK;
    navigation->redirects = 0;
    navigation->replace = replace;
    navigation->target = target;
    memmove(navigation->pending_url, url, strlen(url) + 1);
    *token = navigation->token;
    return WEBSIX_OK;
}

websix_status websix_navigation_begin(websix_navigation *navigation, const char *url, uint64_t *token) {
    return begin(navigation, url, 0, 0, token);
}

websix_status websix_navigation_traverse(websix_navigation *navigation, int direction, uint64_t *token) {
    uint32_t target;
    if (token) *token = 0;
    if (!navigation || !token || (direction != -1 && direction != 1)) return WEBSIX_INVALID;
    if (!navigation->count || (direction == -1 && !navigation->current) ||
        (direction == 1 && navigation->current + 1 >= navigation->count)) return WEBSIX_NOT_FOUND;
    target = direction == -1 ? navigation->current - 1 : navigation->current + 1;
    return begin(navigation, navigation->entries[target]->url, 1, target, token);
}

websix_status websix_navigation_reload(websix_navigation *navigation, uint64_t *token) {
    if (token) *token = 0;
    if (!navigation || !token) return WEBSIX_INVALID;
    if (!navigation->count) return WEBSIX_NOT_FOUND;
    return begin(navigation, navigation->entries[navigation->current]->url, 1, navigation->current, token);
}

websix_status websix_navigation_go(websix_navigation *navigation, int offset, uint64_t *token) {
    int64_t target;
    if (token) *token = 0;
    if (!navigation || !token) return WEBSIX_INVALID;
    target = (int64_t)navigation->current + offset;
    if (!navigation->count || target < 0 || target >= navigation->count) return WEBSIX_NOT_FOUND;
    return begin(navigation, navigation->entries[target]->url, 1, (uint32_t)target, token);
}

websix_status websix_navigation_seed(websix_navigation *navigation, const char *const *urls, uint32_t count, uint32_t current) {
    uint32_t i;
    if (!navigation || !urls || !count || current >= count) return WEBSIX_INVALID;
    if (navigation->count) return WEBSIX_STATE;
    /* a list that is too long keeps the part around the current entry */
    if (count > WEBSIX_NAVIGATION_ENTRIES) {
        uint32_t skip = current >= WEBSIX_NAVIGATION_ENTRIES ? current - WEBSIX_NAVIGATION_ENTRIES + 1 : 0;
        urls += skip;
        current -= skip;
        count = WEBSIX_NAVIGATION_ENTRIES;
    }
    for (i = 0; i < count; ++i)
        if (websix_url_text_check(urls[i]) != WEBSIX_OK) return WEBSIX_INVALID;
    for (i = 0; i < count; ++i) {
        websix_record *entry = calloc(1, sizeof *entry);
        if (!entry) {
            while (i) free(navigation->entries[--i]);
            return WEBSIX_NOMEM;
        }
        memcpy(entry->url, urls[i], strlen(urls[i]) + 1);
        entry->visits = 1;
        navigation->entries[i] = entry;
    }
    navigation->count = count;
    navigation->current = current;
    return WEBSIX_OK;
}

uint32_t websix_navigation_current(const websix_navigation *navigation) {
    return navigation ? navigation->current : 0;
}

const char *websix_navigation_entry(const websix_navigation *navigation, uint32_t index) {
    return navigation && index < navigation->count ? navigation->entries[index]->url : NULL;
}

static websix_status check_token(const websix_navigation *navigation, uint64_t token) {
    if (!navigation || !token) return WEBSIX_INVALID;
    if (token != navigation->token) return WEBSIX_STALE;
    return WEBSIX_OK;
}

websix_status websix_navigation_redirect(websix_navigation *navigation, uint64_t token, const char *url) {
    websix_status status = check_token(navigation, token);
    if (status != WEBSIX_OK) return status;
    if (navigation->phase != WEBSIX_NAV_PROVISIONAL) return WEBSIX_STATE;
    status = websix_url_text_check(url);
    if (status != WEBSIX_OK) return status;
    if (navigation->redirects == WEBSIX_NAVIGATION_REDIRECTS) return WEBSIX_LIMIT;
    ++navigation->redirects;
    memmove(navigation->pending_url, url, strlen(url) + 1);
    return WEBSIX_OK;
}

static void append(websix_navigation *navigation, websix_record *entry) {
    uint32_t i;
    if (navigation->count) {
        for (i = navigation->current + 1; i < navigation->count; ++i)
            free(navigation->entries[i]);
        navigation->count = navigation->current + 1;
    }
    if (navigation->count == WEBSIX_NAVIGATION_ENTRIES) {
        free(navigation->entries[0]);
        memmove(navigation->entries, navigation->entries + 1,
                (WEBSIX_NAVIGATION_ENTRIES - 1) * sizeof navigation->entries[0]);
        memmove(navigation->leads_on, navigation->leads_on + 1, WEBSIX_NAVIGATION_ENTRIES - 1);
        --navigation->count;
    }
    navigation->current = navigation->count;
    navigation->leads_on[navigation->count] = 0;
    navigation->entries[navigation->count++] = entry;
}

websix_status websix_navigation_push(websix_navigation *navigation, const char *url, int64_t time_ms) {
    websix_record *entry;
    websix_status status;
    if (!navigation || time_ms < 0) return WEBSIX_INVALID;
    if (!navigation->count) return WEBSIX_STATE;
    status = websix_url_text_check(url);
    if (status != WEBSIX_OK) return status;
    entry = calloc(1, sizeof *entry);
    if (!entry) return WEBSIX_NOMEM;
    memcpy(entry->url, url, strlen(url) + 1);
    entry->time_ms = time_ms;
    entry->visits = 1;
    append(navigation, entry);
    /* a load under way to an entry by its place would find another one there, it becomes a new entry */
    navigation->replace = 0;
    return WEBSIX_OK;
}

websix_status websix_navigation_step(websix_navigation *navigation, int offset) {
    int64_t target;
    if (!navigation) return WEBSIX_INVALID;
    target = (int64_t)navigation->current + offset;
    if (!navigation->count || target < 0 || target >= navigation->count) return WEBSIX_NOT_FOUND;
    navigation->current = (uint32_t)target;
    return WEBSIX_OK;
}

void websix_navigation_led_on(websix_navigation *navigation) {
    if (navigation && navigation->count && navigation->current && !navigation->replace)
        navigation->leads_on[navigation->current - 1] = 1;
}

int websix_navigation_back_over(const websix_navigation *navigation, int offset) {
    int64_t target;
    if (!navigation || offset >= 0) return offset;
    target = (int64_t)navigation->current + offset;
    while (target > 0 && target < navigation->count && navigation->leads_on[target]) --target;
    /* nothing else before it, better there than nowhere */
    if (target < 0 || target >= navigation->count || navigation->leads_on[target]) return offset;
    return (int)(target - navigation->current);
}

websix_status websix_navigation_rename(websix_navigation *navigation, const char *url) {
    websix_status status;
    if (!navigation) return WEBSIX_INVALID;
    if (!navigation->count) return WEBSIX_STATE;
    status = websix_url_text_check(url);
    if (status != WEBSIX_OK) return status;
    memmove(navigation->entries[navigation->current]->url, url, strlen(url) + 1);
    return WEBSIX_OK;
}

websix_status websix_navigation_commit(websix_navigation *navigation, uint64_t token,
                                     const char *url, const char *title, int64_t time_ms) {
    websix_record *entry;
    websix_status status = check_token(navigation, token);
    if (status != WEBSIX_OK) return status;
    if (navigation->phase != WEBSIX_NAV_PROVISIONAL) return WEBSIX_STATE;
    if (time_ms < 0) return WEBSIX_INVALID;
    status = websix_url_text_check(url);
    if (status != WEBSIX_OK) return status;
    status = websix_text_check(title, WEBSIX_TITLE_CAP, 1);
    if (status != WEBSIX_OK) return status;
    entry = calloc(1, sizeof *entry);
    if (!entry) return WEBSIX_NOMEM;
    memcpy(entry->url, url, strlen(url) + 1);
    memcpy(entry->title, title, strlen(title) + 1);
    entry->time_ms = time_ms;
    entry->visits = 1;
    if (navigation->replace) {
        free(navigation->entries[navigation->target]);
        navigation->entries[navigation->target] = entry;
        navigation->leads_on[navigation->target] = 0;
        navigation->current = navigation->target;
    } else {
        append(navigation, entry);
    }
    navigation->phase = WEBSIX_NAV_COMMITTED;
    navigation->pending_url[0] = '\0';
    return WEBSIX_OK;
}

websix_status websix_navigation_finish(websix_navigation *navigation, uint64_t token) {
    websix_status status = check_token(navigation, token);
    if (status != WEBSIX_OK) return status;
    if (navigation->phase != WEBSIX_NAV_COMMITTED) return WEBSIX_STATE;
    navigation->phase = WEBSIX_NAV_FINISHED;
    return WEBSIX_OK;
}

static websix_status terminate(websix_navigation *navigation, uint64_t token,
                              websix_navigation_phase phase, websix_status reason) {
    websix_status status = check_token(navigation, token);
    if (status != WEBSIX_OK) return status;
    if (navigation->phase != WEBSIX_NAV_PROVISIONAL && navigation->phase != WEBSIX_NAV_COMMITTED)
        return WEBSIX_STATE;
    navigation->phase = phase;
    navigation->failure = reason;
    navigation->pending_url[0] = '\0';
    return WEBSIX_OK;
}

websix_status websix_navigation_fail(websix_navigation *navigation, uint64_t token, websix_status reason) {
    if (reason <= WEBSIX_OK || reason > WEBSIX_SCHEMA) return WEBSIX_INVALID;
    return terminate(navigation, token, WEBSIX_NAV_FAILED, reason);
}

websix_status websix_navigation_cancel(websix_navigation *navigation, uint64_t token) {
    return terminate(navigation, token, WEBSIX_NAV_CANCELLED, WEBSIX_OK);
}

websix_status websix_navigation_read(const websix_navigation *navigation, websix_navigation_snapshot *out) {
    if (!out) return WEBSIX_INVALID;
    memset(out, 0, sizeof *out);
    if (!navigation) return WEBSIX_INVALID;
    out->token = navigation->token;
    out->phase = navigation->phase;
    out->failure = navigation->failure;
    out->redirects = navigation->redirects;
    out->entry_count = navigation->count;
    out->current_index = navigation->current;
    out->can_go_back = navigation->count && navigation->current > 0;
    out->can_go_forward = navigation->count && navigation->current + 1 < navigation->count;
    memcpy(out->pending_url, navigation->pending_url, sizeof out->pending_url);
    if (navigation->count) out->document = *navigation->entries[navigation->current];
    return WEBSIX_OK;
}
