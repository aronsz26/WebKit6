#include "websix_types.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *valid[] = {"", "plain", "Акари", "明かり", "\xf0\x9f\x8c\x99", "\xed\x9f\xbf", "\xf4\x8f\xbf\xbf"};
    const char *invalid[] = {"\x80", "\xc0\xaf", "\xe0\x80\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80",
                             "\xf5\x80\x80\x80", "\xe2\x82", "\xc2x", "\xf0\x80\x80\xaf"};
    char boundary[WEBSIX_URL_CAP + 1];
    size_t i;
    for (i = 0; i < sizeof valid / sizeof valid[0]; ++i)
        assert(websix_text_check(valid[i], WEBSIX_TITLE_CAP, 1) == WEBSIX_OK);
    for (i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        assert(websix_text_check(invalid[i], WEBSIX_TITLE_CAP, 1) == WEBSIX_INVALID);
    assert(websix_text_check(NULL, 10, 1) == WEBSIX_INVALID);
    assert(websix_text_check("", 10, 0) == WEBSIX_INVALID);
    assert(websix_text_check("abc", 0, 1) == WEBSIX_INVALID);
    assert(websix_text_check("abc", 3, 1) == WEBSIX_LIMIT);
    assert(websix_text_check("abc", 4, 1) == WEBSIX_OK);
    memset(boundary, 'a', sizeof boundary);
    boundary[WEBSIX_URL_CAP - 1] = '\0';
    assert(websix_url_text_check(boundary) == WEBSIX_OK);
    boundary[WEBSIX_URL_CAP - 1] = 'a';
    boundary[WEBSIX_URL_CAP] = '\0';
    assert(websix_url_text_check(boundary) == WEBSIX_LIMIT);
    assert(websix_url_text_check("https://example.test/a%20b") == WEBSIX_OK);
    assert(websix_url_text_check("https://example.test/a b") == WEBSIX_INVALID);
    assert(websix_url_text_check("https://example.test/\r\nHeader:value") == WEBSIX_INVALID);
    assert(websix_url_text_check("\x7f") == WEBSIX_INVALID);
    puts("types: UTF-8, empty input, control bytes and length boundaries passed");
    return 0;
}
