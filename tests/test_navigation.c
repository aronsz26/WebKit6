#include "websix_navigation.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void load(websix_navigation *navigation, const char *url, int64_t time_ms) {
    uint64_t token;
    assert(websix_navigation_begin(navigation, url, &token) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, token, url, "page", time_ms) == WEBSIX_OK);
    assert(websix_navigation_finish(navigation, token) == WEBSIX_OK);
}

int main(void) {
    websix_navigation *navigation = NULL;
    websix_navigation_snapshot snapshot, previous;
    uint64_t old_token, token, failed_token;
    uint32_t i;
    char url[100], oversized[WEBSIX_URL_CAP + 1];
    assert(websix_navigation_create(NULL) == WEBSIX_INVALID);
    assert(websix_navigation_create(&navigation) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(snapshot.phase == WEBSIX_NAV_IDLE && !snapshot.entry_count && !snapshot.document.url[0]);
    token = 99;
    assert(websix_navigation_traverse(navigation, -1, &token) == WEBSIX_NOT_FOUND && token == 0);
    assert(websix_navigation_reload(navigation, &token) == WEBSIX_NOT_FOUND);

    assert(websix_navigation_begin(navigation, "https://example.test/old", &old_token) == WEBSIX_OK);
    assert(websix_navigation_finish(navigation, old_token) == WEBSIX_STATE);
    assert(websix_navigation_begin(navigation, "https://example.test/new", &token) == WEBSIX_OK);
    assert(token > old_token);
    assert(websix_navigation_commit(navigation, old_token, "https://example.test/old", "old", 1) == WEBSIX_STALE);
    assert(websix_navigation_redirect(navigation, old_token, "https://example.test/old") == WEBSIX_STALE);
    assert(websix_navigation_fail(navigation, old_token, WEBSIX_IO) == WEBSIX_STALE);
    assert(websix_navigation_cancel(navigation, old_token) == WEBSIX_STALE);
    for (i = 0; i < WEBSIX_NAVIGATION_REDIRECTS; ++i)
        assert(websix_navigation_redirect(navigation, token, "https://example.test/final") == WEBSIX_OK);
    assert(websix_navigation_redirect(navigation, token, "https://example.test/extra") == WEBSIX_LIMIT);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(!snapshot.entry_count && snapshot.redirects == WEBSIX_NAVIGATION_REDIRECTS);
    assert(websix_navigation_commit(navigation, token, "https://example.test/final", "Акари", 2) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, token, "https://example.test/duplicate", "", 2) == WEBSIX_STATE);
    assert(websix_navigation_finish(navigation, token) == WEBSIX_OK);
    assert(websix_navigation_finish(navigation, token) == WEBSIX_STATE);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(snapshot.entry_count == 1 && strcmp(snapshot.document.url, "https://example.test/final") == 0);

    load(navigation, "https://example.test/second", 3);
    load(navigation, "https://example.test/third", 4);
    assert(websix_navigation_traverse(navigation, -1, &failed_token) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.current_index == 2);
    assert(websix_navigation_fail(navigation, failed_token, WEBSIX_IO) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, failed_token, "https://example.test/second", "", 5) == WEBSIX_STATE);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.current_index == 2);
    assert(snapshot.phase == WEBSIX_NAV_FAILED && snapshot.failure == WEBSIX_IO);

    assert(websix_navigation_traverse(navigation, -1, &token) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, token, "https://example.test/second", "second", 5) == WEBSIX_OK);
    assert(websix_navigation_finish(navigation, token) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(snapshot.entry_count == 3 && snapshot.current_index == 1 && snapshot.can_go_forward && snapshot.can_go_back);
    assert(websix_navigation_begin(navigation, "https://example.test/cancelled", &token) == WEBSIX_OK);
    assert(websix_navigation_cancel(navigation, token) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.can_go_forward);
    assert(websix_navigation_redirect(navigation, token, "https://example.test/late") == WEBSIX_STATE);

    assert(websix_navigation_reload(navigation, &token) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, token, "https://example.test/reloaded", "reload", 6) == WEBSIX_OK);
    assert(websix_navigation_finish(navigation, token) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.entry_count == 3 && snapshot.current_index == 1);
    load(navigation, "https://example.test/branch", 7);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.entry_count == 3 && !snapshot.can_go_forward);
    assert(websix_navigation_traverse(navigation, 1, &token) == WEBSIX_NOT_FOUND);
    assert(websix_navigation_traverse(navigation, 2, &token) == WEBSIX_INVALID);

    previous = snapshot;
    memset(oversized, 'x', sizeof oversized);
    oversized[sizeof oversized - 1] = '\0';
    assert(websix_navigation_begin(navigation, oversized, &token) == WEBSIX_LIMIT && token == 0);
    assert(websix_navigation_begin(navigation, "https://example.test/ bad", &token) == WEBSIX_INVALID);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && memcmp(&previous, &snapshot, sizeof snapshot) == 0);

    for (i = 0; i < WEBSIX_NAVIGATION_ENTRIES + 5; ++i) {
        snprintf(url, sizeof url, "https://example.test/%u", i);
        load(navigation, url, i + 10);
    }
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(snapshot.entry_count == WEBSIX_NAVIGATION_ENTRIES && snapshot.current_index == WEBSIX_NAVIGATION_ENTRIES - 1);
    for (i = 0; i < WEBSIX_NAVIGATION_ENTRIES - 1; ++i) {
        assert(websix_navigation_traverse(navigation, -1, &token) == WEBSIX_OK);
        assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
        assert(websix_navigation_commit(navigation, token, snapshot.pending_url, "back", 100) == WEBSIX_OK);
        assert(websix_navigation_finish(navigation, token) == WEBSIX_OK);
    }
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(strcmp(snapshot.document.url, "https://example.test/5") == 0);
    assert(websix_navigation_traverse(navigation, -1, &token) == WEBSIX_NOT_FOUND);
    assert(websix_navigation_begin(navigation, "https://example.test/fail-after-commit", &token) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, token, "https://example.test/fail-after-commit", "", -1) == WEBSIX_INVALID);
    assert(websix_navigation_commit(navigation, token, "https://example.test/fail-after-commit", "", 200) == WEBSIX_OK);
    assert(websix_navigation_fail(navigation, token, WEBSIX_IO) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK);
    assert(snapshot.phase == WEBSIX_NAV_FAILED && snapshot.entry_count == 2);
    /* entries a page adds itself */
    assert(websix_navigation_push(navigation, "https://example.test/pushed", 300) == WEBSIX_OK);
    assert(websix_navigation_push(navigation, "https://example.test/pushed2", 301) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.entry_count == 4 && snapshot.current_index == 3);
    assert(websix_navigation_step(navigation, -2) == WEBSIX_OK && websix_navigation_step(navigation, -2) == WEBSIX_NOT_FOUND);
    assert(websix_navigation_rename(navigation, "https://example.test/renamed") == WEBSIX_OK);
    assert(!strcmp(websix_navigation_entry(navigation, 1), "https://example.test/renamed"));
    /* the load of an entry that such a push removed becomes a new entry */
    assert(websix_navigation_go(navigation, 2, &token) == WEBSIX_OK);
    assert(websix_navigation_push(navigation, "https://example.test/pushed3", 302) == WEBSIX_OK);
    assert(websix_navigation_commit(navigation, token, "https://example.test/pushed2", "", 303) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.entry_count == 4 && snapshot.current_index == 3);
    for (i = 0; i < WEBSIX_NAVIGATION_ENTRIES * 2; ++i)
        assert(websix_navigation_push(navigation, "https://example.test/many", 400) == WEBSIX_OK);
    assert(websix_navigation_read(navigation, &snapshot) == WEBSIX_OK && snapshot.entry_count == WEBSIX_NAVIGATION_ENTRIES);
    {
        /* 0 home, 1 leads on, 2 story */
        websix_navigation *way = NULL;
        assert(websix_navigation_create(&way) == WEBSIX_OK);
        load(way, "https://example.test/home", 1);
        websix_navigation_led_on(way);
        assert(websix_navigation_back_over(way, -1) == -1);
        load(way, "https://example.test/read", 2);
        load(way, "https://story.test/", 3);
        assert(websix_navigation_back_over(way, -1) == -1);
        websix_navigation_led_on(way);
        assert(websix_navigation_back_over(way, -1) == -2);
        assert(websix_navigation_back_over(way, 1) == 1);
        assert(websix_navigation_go(way, -2, &token) == WEBSIX_OK);
        assert(websix_navigation_commit(way, token, "https://example.test/home", "", 4) == WEBSIX_OK);
        websix_navigation_led_on(way);
        /* a touch opened this one, the mark of the entry it replaced is gone */
        load(way, "https://example.test/other", 5);
        load(way, "https://story.test/", 6);
        assert(websix_navigation_back_over(way, -1) == -1);
        websix_navigation_destroy(way);
        /* the first page led on: there is nothing before it */
        assert(websix_navigation_create(&way) == WEBSIX_OK);
        load(way, "https://example.test/read", 1);
        load(way, "https://story.test/", 2);
        websix_navigation_led_on(way);
        assert(websix_navigation_back_over(way, -1) == -1);
        /* the marks move with a full list */
        for (i = 0; i < WEBSIX_NAVIGATION_ENTRIES - 2; ++i) load(way, "https://example.test/more", 3);
        websix_navigation_led_on(way);
        load(way, "https://example.test/last", 4);
        assert(websix_navigation_back_over(way, -2) == -3);
        websix_navigation_destroy(way);
    }
    websix_navigation_destroy(navigation);
    websix_navigation_destroy(NULL);
    puts("navigation: stale callbacks, commit boundaries, redirects, cancellation and bounded traversal passed");
    return 0;
}
