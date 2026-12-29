#define _POSIX_C_SOURCE 200809L
#include "websix_pagesave.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void check_base64(void)
{
    struct {
        const char *plain;
        const char *encoded;
    } cases[] = {
        {"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"}, {"foob", "Zm9vYg=="}, {"fooba", "Zm9vYmE="}, {"foobar", "Zm9vYmFy"},
    };
    char out[64];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        size_t length = strlen(cases[i].plain);
        size_t got = websix_base64_encode((const unsigned char *)cases[i].plain, length, out, sizeof out);
        assert(got == strlen(cases[i].encoded) && !strcmp(out, cases[i].encoded));
        /* exactly the capacity the comment promises is enough, one byte less is not */
        size_t needed = 4 * ((length + 2) / 3) + 1;
        assert(websix_base64_encode((const unsigned char *)cases[i].plain, length, out, needed) == strlen(cases[i].encoded));
        assert(websix_base64_encode((const unsigned char *)cases[i].plain, length, out, needed - 1) == 0 && out[0] == '\0');
    }
    /* every byte value, against a table made by the other direction */
    unsigned char all[256];
    for (int i = 0; i < 256; i++)
        all[i] = (unsigned char)i;
    char big[400];
    assert(websix_base64_encode(all, sizeof all, big, sizeof big) == 344);
    assert(!strncmp(big, "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4vMDEyMzQ1Njc4OTo7PD0+P0BB", 84));
    assert(!strcmp(big + 340, "/w=="));
    assert(websix_base64_encode(NULL, 3, out, sizeof out) == 0);
    assert(websix_base64_encode(all, 1, NULL, 8) == 0);
    assert(websix_base64_encode(all, 1, out, 0) == 0);
}

static void check_library(void)
{
    char dir[] = "/tmp/websix-pagesave-test-XXXXXX";
    assert(mkdtemp(dir));
    char library[300];
    snprintf(library, sizeof library, "%s/saved", dir);
    websix_saved_page *pages = malloc(sizeof *pages * WEBSIX_PAGESAVE_PAGES_MAX);
    assert(pages);
    assert(websix_pagesave_list(library, pages, WEBSIX_PAGESAVE_PAGES_MAX) == 0);

    char first[17], second[17], third[17];
    const char *html = "<!doctype html><title>One</title><p>Hello \xD0\xBC\xD0\xB8\xD1\x80</p>";
    assert(websix_pagesave_save(library, "https://example.org/a?b=1", "One", 1000, html, strlen(html), first, sizeof first) == WEBSIX_PAGESAVE_OK);
    assert(strlen(first) == 16);
    assert(websix_pagesave_save(library, "https://example.org/b", "Two\nwith\tbreaks", 3000, html, strlen(html), second, sizeof second) == WEBSIX_PAGESAVE_OK);
    /* the same page saved at another time is another page, saved at the same time again it replaces nothing it just writes the same files */
    assert(websix_pagesave_save(library, "https://example.org/a?b=1", "One", 2000, html, strlen(html), third, sizeof third) == WEBSIX_PAGESAVE_OK);
    assert(strcmp(first, third) && strcmp(second, third));

    int count = websix_pagesave_list(library, pages, WEBSIX_PAGESAVE_PAGES_MAX);
    assert(count == 3);
    /* newest first */
    assert(pages[0].saved_at == 3000 && !strcmp(pages[0].id, second) && !strcmp(pages[0].title, "Two with breaks"));
    assert(pages[1].saved_at == 2000 && pages[2].saved_at == 1000);
    assert(!strcmp(pages[2].url, "https://example.org/a?b=1") && pages[2].bytes == strlen(html));

    size_t length = 0;
    char *read = websix_pagesave_read(library, first, &length);
    assert(read && length == strlen(html) && !strcmp(read, html));
    free(read);
    assert(!websix_pagesave_read(library, "../../etc/passwd", &length));
    assert(!websix_pagesave_read(library, "0000000000000000", &length));

    /* a title or an address that does not fit is cut at a character, not in the middle of one */
    char long_title[400];
    for (size_t i = 0; i + 1 < sizeof long_title; i += 2) {
        long_title[i] = (char)0xD0;
        long_title[i + 1] = (char)0xB6;
    }
    long_title[sizeof long_title - 1] = '\0';
    char fourth[17];
    assert(websix_pagesave_save(library, "https://example.org/long", long_title, 4000, html, strlen(html), fourth, sizeof fourth) == WEBSIX_PAGESAVE_OK);
    count = websix_pagesave_list(library, pages, WEBSIX_PAGESAVE_PAGES_MAX);
    assert(count == 4 && pages[0].saved_at == 4000);
    size_t title_length = strlen(pages[0].title);
    assert(title_length < WEBSIX_PAGESAVE_TITLE_MAX && title_length % 2 == 0);

    /* argument checks */
    char none[17];
    assert(websix_pagesave_save(library, "", "t", 1, html, strlen(html), none, sizeof none) == WEBSIX_PAGESAVE_BAD_ARGUMENT);
    assert(websix_pagesave_save(library, "https://a.test/", "t", 1, "", 0, none, sizeof none) == WEBSIX_PAGESAVE_BAD_ARGUMENT);
    assert(websix_pagesave_save(library, "https://a.test/", "t", 1, html, strlen(html), none, 8) == WEBSIX_PAGESAVE_BAD_ARGUMENT);
    assert(websix_pagesave_save(NULL, "https://a.test/", "t", 1, html, strlen(html), none, sizeof none) == WEBSIX_PAGESAVE_BAD_ARGUMENT);
    assert(websix_pagesave_save(library, "https://a.test/", "t", 1, html, (size_t)WEBSIX_PAGESAVE_PAGE_BYTES_MAX + 1, none, sizeof none)
           == WEBSIX_PAGESAVE_TOO_LARGE);
    assert(none[0] == '\0');

    /* a meta with no page, a page with no meta and a broken meta are not listed */
    char path[400];
    snprintf(path, sizeof path, "%s/%s.html", library, third);
    assert(unlink(path) == 0);
    assert(websix_pagesave_list(library, pages, WEBSIX_PAGESAVE_PAGES_MAX) == 3);
    snprintf(path, sizeof path, "%s/%s.meta", library, first);
    FILE *file = fopen(path, "wb");
    assert(file);
    fputs("not four lines", file);
    fclose(file);
    assert(websix_pagesave_list(library, pages, WEBSIX_PAGESAVE_PAGES_MAX) == 2);

    /* remove */
    assert(websix_pagesave_remove(library, second) == WEBSIX_PAGESAVE_OK);
    assert(websix_pagesave_list(library, pages, WEBSIX_PAGESAVE_PAGES_MAX) == 1);
    assert(websix_pagesave_remove(library, second) == WEBSIX_PAGESAVE_MISSING);
    assert(websix_pagesave_remove(library, "../x") == WEBSIX_PAGESAVE_BAD_ARGUMENT);
    struct stat info;
    snprintf(path, sizeof path, "%s/%s.html", library, second);
    assert(stat(path, &info) != 0 && errno == ENOENT);

    free(pages);
    char command[400];
    snprintf(command, sizeof command, "rm -rf '%s'", dir);
    assert(system(command) == 0);
}

static void check_limit(void)
{
    char dir[] = "/tmp/websix-pagesave-limit-XXXXXX";
    assert(mkdtemp(dir));
    char id[17], url[64];
    int saved = 0;
    websix_pagesave_status status = WEBSIX_PAGESAVE_OK;
    for (int i = 0; i < WEBSIX_PAGESAVE_PAGES_MAX + 5 && status == WEBSIX_PAGESAVE_OK; i++) {
        snprintf(url, sizeof url, "https://many.test/%d", i);
        status = websix_pagesave_save(dir, url, "m", 1000 + i, "<p>x</p>", 8, id, sizeof id);
        if (status == WEBSIX_PAGESAVE_OK)
            saved++;
    }
    /* the library takes exactly its limit and then says it is full, without writing anything */
    assert(saved == WEBSIX_PAGESAVE_PAGES_MAX && status == WEBSIX_PAGESAVE_FULL && id[0] == '\0');
    websix_saved_page *pages = malloc(sizeof *pages * (WEBSIX_PAGESAVE_PAGES_MAX + 5));
    assert(pages);
    assert(websix_pagesave_list(dir, pages, WEBSIX_PAGESAVE_PAGES_MAX + 5) == WEBSIX_PAGESAVE_PAGES_MAX);
    /* a page that is removed makes room for one */
    assert(websix_pagesave_remove(dir, pages[0].id) == WEBSIX_PAGESAVE_OK);
    assert(websix_pagesave_save(dir, "https://again.test/", "a", 5000, "<p>y</p>", 8, id, sizeof id) == WEBSIX_PAGESAVE_OK);
    free(pages);
    char command[400];
    snprintf(command, sizeof command, "rm -rf '%s'", dir);
    assert(system(command) == 0);
}

int main(void)
{
    check_base64();
    check_library();
    check_limit();
    puts("pagesave ok");
    return 0;
}
