#define _POSIX_C_SOURCE 200809L
#include "websix_sitegrants.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "test_sitegrants: %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

static void test_table(void)
{
    websix_sitegrants *grants = websix_sitegrants_create("test 1", 3);
    CHECK(grants != NULL);
    CHECK(websix_sitegrants_get(grants, "https://a.example") == WEBSIX_GRANT_NONE);
    CHECK(websix_sitegrants_set(grants, "https://a.example", WEBSIX_GRANT_ALLOW) == 0);
    CHECK(websix_sitegrants_set(grants, "https://b.example", WEBSIX_GRANT_DENY) == 0);
    CHECK(websix_sitegrants_get(grants, "https://a.example") == WEBSIX_GRANT_ALLOW);
    CHECK(websix_sitegrants_get(grants, "https://b.example") == WEBSIX_GRANT_DENY);
    CHECK(websix_sitegrants_get(grants, "https://c.example") == WEBSIX_GRANT_NONE);
    /* a decision that changes moves the site to the newest place */
    CHECK(websix_sitegrants_set(grants, "https://a.example", WEBSIX_GRANT_DENY) == 0);
    CHECK(websix_sitegrants_count(grants) == 2);
    CHECK(!strcmp(websix_sitegrants_key_at(grants, 0), "https://b.example"));
    CHECK(!strcmp(websix_sitegrants_key_at(grants, 1), "https://a.example"));
    CHECK(websix_sitegrants_grant_at(grants, 1) == WEBSIX_GRANT_DENY);
    /* past the limit the oldest decision goes */
    CHECK(websix_sitegrants_set(grants, "https://c.example", WEBSIX_GRANT_ALLOW) == 0);
    CHECK(websix_sitegrants_set(grants, "https://d.example", WEBSIX_GRANT_ALLOW) == 0);
    CHECK(websix_sitegrants_count(grants) == 3);
    CHECK(websix_sitegrants_get(grants, "https://b.example") == WEBSIX_GRANT_NONE);
    CHECK(websix_sitegrants_get(grants, "https://d.example") == WEBSIX_GRANT_ALLOW);
    CHECK(websix_sitegrants_remove(grants, "https://d.example") == 1);
    CHECK(websix_sitegrants_remove(grants, "https://d.example") == 0);
    CHECK(websix_sitegrants_key_at(grants, 9) == NULL);
    CHECK(websix_sitegrants_grant_at(grants, 9) == WEBSIX_GRANT_NONE);
    websix_sitegrants_clear(grants);
    CHECK(websix_sitegrants_count(grants) == 0);
    websix_sitegrants_destroy(grants);
}

static void test_rejections(void)
{
    char long_key[WEBSIX_GRANT_KEY_MAX + 2];
    websix_sitegrants *grants = websix_sitegrants_create("test 1", 8);
    CHECK(websix_sitegrants_set(grants, "", WEBSIX_GRANT_ALLOW) == -1);
    CHECK(websix_sitegrants_set(grants, NULL, WEBSIX_GRANT_ALLOW) == -1);
    CHECK(websix_sitegrants_set(grants, "a\tb", WEBSIX_GRANT_ALLOW) == -1);
    CHECK(websix_sitegrants_set(grants, "a\nb", WEBSIX_GRANT_ALLOW) == -1);
    CHECK(websix_sitegrants_set(grants, "https://a.example", WEBSIX_GRANT_NONE) == -1);
    memset(long_key, 'a', sizeof long_key - 1);
    long_key[sizeof long_key - 1] = '\0';
    CHECK(websix_sitegrants_set(grants, long_key, WEBSIX_GRANT_ALLOW) == -1);
    long_key[WEBSIX_GRANT_KEY_MAX] = '\0';
    CHECK(websix_sitegrants_set(grants, long_key, WEBSIX_GRANT_ALLOW) == 0);
    CHECK(websix_sitegrants_create("", 4) == NULL);
    CHECK(websix_sitegrants_create("x", 0) == NULL);
    CHECK(websix_sitegrants_count(NULL) == 0);
    websix_sitegrants_destroy(grants);
}

static void write_file(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    CHECK(file != NULL);
    if (!file)
        return;
    fputs(text, file);
    fclose(file);
}

static void test_file(void)
{
    char path[] = "/tmp/websix-sitegrants-XXXXXX";
    int descriptor = mkstemp(path);
    websix_sitegrants *grants = websix_sitegrants_create("websix-test 1", 8);
    websix_sitegrants *again = websix_sitegrants_create("websix-test 1", 8);
    websix_sitegrants *other = websix_sitegrants_create("websix-test 2", 8);
    char missing[sizeof path + 8];
    CHECK(descriptor >= 0);
    close(descriptor);
    websix_sitegrants_set(grants, "https://a.example", WEBSIX_GRANT_ALLOW);
    websix_sitegrants_set(grants, "https://b.example:8080", WEBSIX_GRANT_DENY);
    CHECK(websix_sitegrants_save(grants, path) == 0);
    CHECK(websix_sitegrants_load(again, path) == 0);
    CHECK(websix_sitegrants_count(again) == 2);
    CHECK(websix_sitegrants_get(again, "https://a.example") == WEBSIX_GRANT_ALLOW);
    CHECK(websix_sitegrants_get(again, "https://b.example:8080") == WEBSIX_GRANT_DENY);
    /* another header is another format: the table stays empty */
    websix_sitegrants_set(other, "https://stale.example", WEBSIX_GRANT_ALLOW);
    CHECK(websix_sitegrants_load(other, path) == 0);
    CHECK(websix_sitegrants_count(other) == 0);
    /* a missing file is an empty table, not a failure */
    snprintf(missing, sizeof missing, "%s.none", path);
    websix_sitegrants_set(again, "https://stale.example", WEBSIX_GRANT_ALLOW);
    CHECK(websix_sitegrants_load(again, missing) == 0);
    CHECK(websix_sitegrants_count(again) == 0);
    /* lines without a tab, with an unknown word, an empty key and a last line without a break */
    write_file(path, "websix-test 1\nno tab here\n\tgranted\nhttps://c.example\tmaybe\nhttps://d.example\tgranted\nhttps://e.example\tdenied");
    CHECK(websix_sitegrants_load(again, path) == 0);
    CHECK(websix_sitegrants_count(again) == 2);
    CHECK(websix_sitegrants_get(again, "https://d.example") == WEBSIX_GRANT_ALLOW);
    CHECK(websix_sitegrants_get(again, "https://e.example") == WEBSIX_GRANT_DENY);
    /* the file of the notifications before this module has the same shape */
    write_file(path, "websix-test 1\n");
    CHECK(websix_sitegrants_load(again, path) == 0);
    CHECK(websix_sitegrants_count(again) == 0);
    /* a line longer than a key can be is skipped whole, the next one still reads */
    {
        FILE *file = fopen(path, "w");
        CHECK(file != NULL);
        if (file) {
            fputs("websix-test 1\n", file);
            for (int i = 0; i < 2000; ++i)
                fputc('x', file);
            fputs("\tgranted\nhttps://f.example\tgranted\n", file);
            fclose(file);
        }
    }
    CHECK(websix_sitegrants_load(again, path) == 0);
    CHECK(websix_sitegrants_count(again) == 1);
    CHECK(websix_sitegrants_get(again, "https://f.example") == WEBSIX_GRANT_ALLOW);
    /* a directory that does not exist fails the save and leaves nothing behind */
    CHECK(websix_sitegrants_save(grants, "/nonexistent-websix-dir/grants.txt") == -1);
    remove(path);
    websix_sitegrants_destroy(grants);
    websix_sitegrants_destroy(again);
    websix_sitegrants_destroy(other);
}

int main(void)
{
    test_table();
    test_rejections();
    test_file();
    if (failures) {
        fprintf(stderr, "test_sitegrants: %d failures\n", failures);
        return 1;
    }
    puts("test_sitegrants: passed");
    return 0;
}
