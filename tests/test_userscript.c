#define _POSIX_C_SOURCE 200809L
#include "websix_userscript.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char sample[] =
    "// ==UserScript==\n"
    "// @name         Sample script\n"
    "// @name:ru      Пример\n"
    "// @namespace    https://example.org/scripts\n"
    "// @version      1.2.3\n"
    "// @description  does a thing\n"
    "// @match        https://*.example.com/path/*\n"
    "// @match        *://exact.test/\n"
    "// @include      http://old.example.net/*\n"
    "// @include      /^https?:\\/\\/regex\\.example\\//\n"
    "// @exclude      *://*.example.com/path/private*\n"
    "// @exclude-match https://skip.example.com/*\n"
    "// @run-at       document-start\n"
    "// @grant        GM_setValue\n"
    "// @grant        GM_notification\n"
    "// @require      https://example.org/lib.js\n"
    "// @resource     css https://example.org/a.css\n"
    "// ==/UserScript==\n"
    "(function(){ })();\n";

static websix_userscript *parsed(const char *source)
{
    websix_userscript *script = malloc(sizeof *script);
    assert(script);
    assert(websix_userscript_parse(source, strlen(source), script) == WEBSIX_USERSCRIPT_OK);
    return script;
}

static void check_parse(void)
{
    websix_userscript *script = parsed(sample);
    assert(!strcmp(script->name, "Sample script"));
    assert(!strcmp(script->name_space, "https://example.org/scripts"));
    assert(!strcmp(script->version, "1.2.3"));
    assert(!strcmp(script->description, "does a thing"));
    assert(script->run_at == WEBSIX_USERSCRIPT_RUN_START);
    assert(script->match_count == 2 && script->include_count == 1 && script->exclude_count == 1 && script->exclude_match_count == 1);
    assert(script->regex_rules == 1);
    assert(script->grant_count == 2 && !script->grant_none);
    assert(script->unsupported_grants == 1);
    assert(script->require_count == 1 && script->resource_count == 1);
    free(script);

    /* no @grant is the same as @grant none, and the default is to run when the document is parsed */
    script = parsed("// ==UserScript==\n// @name  Plain\n// @match *://a.test/*\n// ==/UserScript==\n");
    assert(script->grant_none && script->run_at == WEBSIX_USERSCRIPT_RUN_IDLE);
    free(script);
    script = parsed("// ==UserScript==\n// @name  Body\n// @run-at document-body\n// ==/UserScript==\n");
    assert(script->run_at == WEBSIX_USERSCRIPT_RUN_END);
    free(script);
    script = parsed("\xEF\xBB\xBF  // ==UserScript==\r\n//   @name   Windows lines  \r\n// ==/UserScript==\r\n");
    assert(!strcmp(script->name, "Windows lines"));
    free(script);
}

static void check_parse_errors(void)
{
    websix_userscript *script = malloc(sizeof *script);
    assert(script);
    const char *no_block = "console.log(1);\n";
    assert(websix_userscript_parse(no_block, strlen(no_block), script) == WEBSIX_USERSCRIPT_NO_BLOCK);
    const char *open_block = "// ==UserScript==\n// @name X\n";
    assert(websix_userscript_parse(open_block, strlen(open_block), script) == WEBSIX_USERSCRIPT_NO_BLOCK);
    const char *no_name = "// ==UserScript==\n// @match *://a.test/*\n// ==/UserScript==\n";
    assert(websix_userscript_parse(no_name, strlen(no_name), script) == WEBSIX_USERSCRIPT_NO_NAME);
    assert(websix_userscript_parse(NULL, 0, script) == WEBSIX_USERSCRIPT_BAD_ARGUMENT);
    assert(websix_userscript_parse("x", 1, NULL) == WEBSIX_USERSCRIPT_BAD_ARGUMENT);

    /* the block must start near the top of the file */
    size_t pad = WEBSIX_USERSCRIPT_HEADER_WINDOW + 10;
    char *late = malloc(pad + 64);
    assert(late);
    memset(late, '\n', pad);
    strcpy(late + pad, "// ==UserScript==\n// @name Late\n// ==/UserScript==\n");
    assert(websix_userscript_parse(late, strlen(late + pad) + pad, script) == WEBSIX_USERSCRIPT_NO_BLOCK);
    free(late);

    /* a value that does not fit is refused, not cut */
    char name[400];
    memset(name, 'a', sizeof name - 1);
    name[sizeof name - 1] = '\0';
    char text[600];
    snprintf(text, sizeof text, "// ==UserScript==\n// @name %s\n// ==/UserScript==\n", name);
    assert(websix_userscript_parse(text, strlen(text), script) == WEBSIX_USERSCRIPT_TOO_LARGE);

    /* too many rules */
    char *many = malloc(8192);
    assert(many);
    strcpy(many, "// ==UserScript==\n// @name Many\n");
    for (int i = 0; i < WEBSIX_USERSCRIPT_PATTERNS + 1; i++)
        strcat(many, "// @match *://a.test/*\n");
    strcat(many, "// ==/UserScript==\n");
    assert(websix_userscript_parse(many, strlen(many), script) == WEBSIX_USERSCRIPT_TOO_MANY);
    free(many);

    char *big = malloc(WEBSIX_USERSCRIPT_SOURCE_MAX + 2);
    assert(big);
    memset(big, 'x', WEBSIX_USERSCRIPT_SOURCE_MAX + 1);
    assert(websix_userscript_parse(big, WEBSIX_USERSCRIPT_SOURCE_MAX + 1, script) == WEBSIX_USERSCRIPT_TOO_LARGE);
    free(big);
    free(script);
}

typedef struct {
    const char *url;
    int expected;
} match_case;

static void check_matching(void)
{
    websix_userscript *script = parsed(sample);
    static const match_case cases[] = {
        {"https://www.example.com/path/page", 1},
        {"https://example.com/path/", 1},
        {"https://deep.sub.example.com/path/x?y=1#frag", 1},
        {"http://www.example.com/path/page", 0},
        {"https://notexample.com/path/page", 0},
        {"https://www.example.com/other", 0},
        {"https://www.example.com/path/private/x", 0},
        {"https://skip.example.com/path/x", 0},
        {"http://exact.test/", 1},
        {"https://EXACT.test:8443/", 1},
        {"https://exact.test/a", 0},
        {"http://old.example.net/anything", 1},
        {"HTTP://OLD.EXAMPLE.NET/Anything", 1},
        {"https://old.example.net/anything", 0},
        {"https://regex.example/", 0},
        {"ftp://exact.test/", 0},
        {"file:///etc/hosts", 0},
        {"about:blank", 0},
        {"", 0},
        {"https://user:pw@www.example.com/path/a", 1},
        {"https://www.example.com./path/a", 1},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (websix_userscript_matches(script, cases[i].url) != cases[i].expected) {
            fprintf(stderr, "match case %zu: %s\n", i, cases[i].url);
            assert(0);
        }
    }
    assert(!websix_userscript_matches(NULL, "https://exact.test/"));
    assert(!websix_userscript_matches(script, NULL));
    free(script);

    /* a script with no rule runs nowhere, all_urls and * reach every http page */
    script = parsed("// ==UserScript==\n// @name Nowhere\n// ==/UserScript==\n");
    assert(!websix_userscript_matches(script, "https://a.test/"));
    free(script);
    script = parsed("// ==UserScript==\n// @name All\n// @match <all_urls>\n// ==/UserScript==\n");
    assert(websix_userscript_matches(script, "https://a.test/x") && websix_userscript_matches(script, "http://b.test/"));
    assert(!websix_userscript_matches(script, "chrome://settings"));
    free(script);
    script = parsed("// ==UserScript==\n// @name Star\n// @include *\n// ==/UserScript==\n");
    assert(websix_userscript_matches(script, "https://a.test/x?y=z"));
    free(script);
    script = parsed("// ==UserScript==\n// @name Query\n// @match https://a.test/search?q=*\n// ==/UserScript==\n");
    assert(websix_userscript_matches(script, "https://a.test/search?q=cats"));
    assert(!websix_userscript_matches(script, "https://a.test/search"));
    free(script);
    /* a long run of stars against a long address ends in bounded time */
    script = parsed("// ==UserScript==\n// @name Stars\n// @include *a*a*a*a*a*a*a*a*b\n// ==/UserScript==\n");
    char url[2000] = "http://x.test/";
    memset(url + 14, 'a', 1900);
    url[1914] = '\0';
    assert(!websix_userscript_matches(script, url));
    free(script);
}

static void check_id(void)
{
    websix_userscript *a = parsed(sample);
    websix_userscript *b = parsed(sample);
    char first[17], second[17];
    websix_userscript_id(a, first, sizeof first);
    websix_userscript_id(b, second, sizeof second);
    assert(strlen(first) == 16 && !strcmp(first, second));
    strcpy(b->name, "Another");
    websix_userscript_id(b, second, sizeof second);
    assert(strcmp(first, second));
    /* the namespace and the name do not run together */
    strcpy(a->name_space, "ab");
    strcpy(a->name, "c");
    strcpy(b->name_space, "a");
    strcpy(b->name, "bc");
    websix_userscript_id(a, first, sizeof first);
    websix_userscript_id(b, second, sizeof second);
    assert(strcmp(first, second));
    char small[8];
    websix_userscript_id(a, small, sizeof small);
    assert(small[0] == '\0');
    free(a);
    free(b);
}

static void check_grants(void)
{
    assert(websix_userscript_grant_supported("GM_getValue"));
    assert(websix_userscript_grant_supported("GM.setValue"));
    assert(websix_userscript_grant_supported("none"));
    assert(!websix_userscript_grant_supported("GM_notification"));
    assert(!websix_userscript_grant_supported("gm_getvalue"));
    assert(!websix_userscript_grant_supported(""));
    assert(!websix_userscript_grant_supported(NULL));
}

static void check_library(void)
{
    char dir[] = "/tmp/websix-userscript-test-XXXXXX";
    assert(mkdtemp(dir));
    char library[300];
    snprintf(library, sizeof library, "%s/scripts", dir);

    websix_userscript_item items[WEBSIX_USERSCRIPTS_MAX];
    /* a directory that does not exist holds nothing */
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 0);

    char id[17];
    assert(websix_userscripts_install(library, sample, strlen(sample), id, sizeof id) == WEBSIX_USERSCRIPT_OK);
    assert(strlen(id) == 16);
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 1);
    assert(!strcmp(items[0].id, id) && !strcmp(items[0].name, "Sample script") && items[0].enabled && !items[0].grant_none);
    assert(items[0].rule_count == 3 && items[0].unsupported == 4);

    size_t length = 0;
    char *read = websix_userscripts_read(library, id, &length);
    assert(read && length == strlen(sample) && !strcmp(read, sample));
    free(read);
    assert(!websix_userscripts_read(library, "../../etc/passwd", &length));
    assert(!websix_userscripts_read(library, "0123456789abcdeg", &length));

    /* turning off keeps the file and marks it, turning on takes the mark away */
    assert(websix_userscripts_set_enabled(library, id, 0) == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 1 && !items[0].enabled);
    assert(websix_userscripts_set_enabled(library, id, 1) == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 1 && items[0].enabled);
    assert(websix_userscripts_set_enabled(library, "0000000000000000", 0) == WEBSIX_USERSCRIPT_MISSING);
    assert(websix_userscripts_set_enabled(library, "../x", 0) == WEBSIX_USERSCRIPT_BAD_ARGUMENT);

    /* the same script installed again replaces itself and keeps its mark */
    assert(websix_userscripts_set_enabled(library, id, 0) == WEBSIX_USERSCRIPT_OK);
    const char *newer = "// ==UserScript==\n// @name Sample script\n// @namespace https://example.org/scripts\n// @version 2.0\n// ==/UserScript==\n";
    char again[17];
    assert(websix_userscripts_install(library, newer, strlen(newer), again, sizeof again) == WEBSIX_USERSCRIPT_OK);
    assert(!strcmp(again, id));
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 1 && !strcmp(items[0].version, "2.0") && !items[0].enabled);

    /* a refused source leaves the library as it was */
    char none[17];
    assert(websix_userscripts_install(library, "alert(1)", 8, none, sizeof none) == WEBSIX_USERSCRIPT_NO_BLOCK && none[0] == '\0');
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 1);

    /* values */
    char out[64];
    size_t got = 99;
    assert(websix_userscripts_value_get(library, id, "k", out, sizeof out, &got) == WEBSIX_USERSCRIPT_MISSING && got == 0);
    assert(websix_userscripts_value_set(library, id, "k", "{\"a\":1}", 7) == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_value_get(library, id, "k", out, sizeof out, &got) == WEBSIX_USERSCRIPT_OK && got == 7 && !strcmp(out, "{\"a\":1}"));
    assert(websix_userscripts_value_set(library, id, "k", "2", 1) == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_value_get(library, id, "k", out, sizeof out, &got) == WEBSIX_USERSCRIPT_OK && !strcmp(out, "2"));
    assert(websix_userscripts_value_set(library, id, "with space\nand line", "\"x\"", 3) == WEBSIX_USERSCRIPT_OK);
    char small[2];
    assert(websix_userscripts_value_get(library, id, "k", small, 1, &got) == WEBSIX_USERSCRIPT_TOO_LARGE);
    assert(websix_userscripts_value_set(library, id, "empty", "", 0) == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_value_get(library, id, "empty", out, sizeof out, &got) == WEBSIX_USERSCRIPT_OK && got == 0);
    assert(websix_userscripts_value_set(library, id, "", "1", 1) == WEBSIX_USERSCRIPT_TOO_LARGE);
    char *huge = malloc(WEBSIX_USERSCRIPT_VALUE_MAX + 1);
    assert(huge);
    memset(huge, 'v', WEBSIX_USERSCRIPT_VALUE_MAX + 1);
    assert(websix_userscripts_value_set(library, id, "huge", huge, WEBSIX_USERSCRIPT_VALUE_MAX + 1) == WEBSIX_USERSCRIPT_TOO_LARGE);
    free(huge);

    char keys[256];
    websix_userscript_status status;
    int count = websix_userscripts_value_keys(library, id, keys, sizeof keys, &status);
    assert(count == 3 && status == WEBSIX_USERSCRIPT_OK);
    assert(strstr(keys, "k\n") && strstr(keys, "empty\n") && strstr(keys, "with space\nand line\n"));
    char tiny[4];
    assert(websix_userscripts_value_keys(library, id, tiny, sizeof tiny, &status) == -1 && status == WEBSIX_USERSCRIPT_TOO_LARGE);
    assert(websix_userscripts_value_delete(library, id, "k") == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_value_delete(library, id, "k") == WEBSIX_USERSCRIPT_MISSING);
    assert(websix_userscripts_value_get(library, id, "k", out, sizeof out, &got) == WEBSIX_USERSCRIPT_MISSING);
    assert(websix_userscripts_value_keys(library, "1111111111111111", keys, sizeof keys, &status) == 0);

    /* remove takes the script, the mark and the values */
    assert(websix_userscripts_remove(library, id) == WEBSIX_USERSCRIPT_OK);
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == 0);
    assert(websix_userscripts_remove(library, id) == WEBSIX_USERSCRIPT_MISSING);
    char values[400];
    snprintf(values, sizeof values, "%s/%s.values", library, id);
    struct stat info;
    assert(stat(values, &info) != 0 && errno == ENOENT);

    /* the library takes at most WEBSIX_USERSCRIPTS_MAX scripts, replacing one still works when it is full */
    char source[256], last[17] = "";
    for (int i = 0; i < WEBSIX_USERSCRIPTS_MAX; i++) {
        snprintf(source, sizeof source, "// ==UserScript==\n// @name Script %d\n// ==/UserScript==\n", i);
        assert(websix_userscripts_install(library, source, strlen(source), last, sizeof last) == WEBSIX_USERSCRIPT_OK);
    }
    assert(websix_userscripts_list(library, items, WEBSIX_USERSCRIPTS_MAX) == WEBSIX_USERSCRIPTS_MAX);
    snprintf(source, sizeof source, "// ==UserScript==\n// @name Script %d\n// ==/UserScript==\n", WEBSIX_USERSCRIPTS_MAX);
    assert(websix_userscripts_install(library, source, strlen(source), none, sizeof none) == WEBSIX_USERSCRIPT_FULL);
    snprintf(source, sizeof source, "// ==UserScript==\n// @name Script 3\n// @version 9\n// ==/UserScript==\n");
    assert(websix_userscripts_install(library, source, strlen(source), none, sizeof none) == WEBSIX_USERSCRIPT_OK);

    char command[400];
    snprintf(command, sizeof command, "rm -rf '%s'", dir);
    assert(system(command) == 0);
}

int main(void)
{
    check_parse();
    check_parse_errors();
    check_matching();
    check_id();
    check_grants();
    check_library();
    puts("userscript ok");
    return 0;
}
