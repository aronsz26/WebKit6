#include "websix_address.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WEBSIX_ADDRESS_TEST_CAPACITY 4096

typedef struct {
    const char *input;
    websix_address_kind kind;
    const char *output;
} resolve_case;

static const resolve_case resolve_cases[] = {
    {"example.com", WEBSIX_ADDRESS_URL, "https://example.com"},
    {"  example.com/path?x=1  ", WEBSIX_ADDRESS_URL, "https://example.com/path?x=1"},
    {"example.com:8443/a#b", WEBSIX_ADDRESS_URL, "https://example.com:8443/a#b"},
    {"http://a.b", WEBSIX_ADDRESS_URL, "http://a.b"},
    {"HTTPS://A.B/x", WEBSIX_ADDRESS_URL, "HTTPS://A.B/x"},
    {"https://", WEBSIX_ADDRESS_INVALID, ""},
    {"http://", WEBSIX_ADDRESS_INVALID, ""},
    {"localhost", WEBSIX_ADDRESS_URL, "http://localhost"},
    {"localhost:8080/x", WEBSIX_ADDRESS_URL, "http://localhost:8080/x"},
    {"192.168.1.10", WEBSIX_ADDRESS_URL, "http://192.168.1.10"},
    {"192.168.1.10:8080/a", WEBSIX_ADDRESS_URL, "http://192.168.1.10:8080/a"},
    {"printer.local/status", WEBSIX_ADDRESS_URL, "http://printer.local/status"},
    {"[::1]:80", WEBSIX_ADDRESS_URL, "http://[::1]:80"},
    {"file.txt", WEBSIX_ADDRESS_URL, "https://file.txt"},
    {"1.2.3", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=1.2.3"},
    {"3.14", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=3.14"},
    {"999.1.1.1.1", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=999.1.1.1.1"},
    {"x.y.", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=x.y."},
    {"host:99999", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=host%3A99999"},
    {"hello", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=hello"},
    {"hello world", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=hello+world"},
    {"a&b=c d", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=a%26b%3Dc+d"},
    {"привет", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=%D0%BF%D1%80%D0%B8%D0%B2%D0%B5%D1%82"},
    {"javascript:alert(1)", WEBSIX_ADDRESS_SEARCH, "https://duckduckgo.com/?q=javascript%3Aalert%281%29"},
    {"ftp://x.y", WEBSIX_ADDRESS_INVALID, ""},
    {"file:///etc/passwd", WEBSIX_ADDRESS_INVALID, ""},
    {"", WEBSIX_ADDRESS_INVALID, ""},
    {"   \t ", WEBSIX_ADDRESS_INVALID, ""},
    {"a\x01" "b", WEBSIX_ADDRESS_INVALID, ""},
};

typedef struct {
    const char *url;
    int found;
    const char *host;
} host_case;

static const host_case host_cases[] = {
    {"https://www.example.com/a", 1, "example.com"},
    {"http://example.com", 1, "example.com"},
    {"HTTPS://Example.COM:8443/x", 1, "Example.COM"},
    {"http://user:pw@host.org:8080/x", 1, "host.org"},
    {"https://[::1]/", 1, "[::1]"},
    {"https://www.", 1, "www."},
    {"https:///", 0, ""},
    {"ftp://x.y", 0, ""},
    {"example.com", 0, ""},
    {"", 0, ""},
};

typedef struct {
    const char *url;
    const char *page;
    websix_external_kind kind;
} external_case;

static const external_case external_cases[] = {
    {"tg://resolve?domain=durov", "https://example.com/", WEBSIX_EXTERNAL_SCHEME},
    {"mailto:a@b.c", "https://example.com/", WEBSIX_EXTERNAL_SCHEME},
    {"tel:+123456", NULL, WEBSIX_EXTERNAL_SCHEME},
    {"itms-apps://apps.apple.com/app/id1", "", WEBSIX_EXTERNAL_SCHEME},
    {"TG://x", "https://example.com/", WEBSIX_EXTERNAL_SCHEME},
    {"a+b-c.d:x", "https://example.com/", WEBSIX_EXTERNAL_SCHEME},
    {"javascript:alert(1)", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"JavaScript:alert(1)", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"data:text/html,x", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"file:///etc/passwd", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"blob:https://example.com/1", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"about:blank", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"view-source:https://example.com", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"wss://example.com/s", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"ftp://example.com/", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"itms-services://?action=download-manifest&url=x", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"1tg://x", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"t g://x", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"tg//x", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"://x", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"tg://x\ny", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"tg://x\x7f", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"https://youtube.com/watch?v=1", "https://example.com/", WEBSIX_EXTERNAL_UNIVERSAL},
    {"HTTP://YouTube.com/", NULL, WEBSIX_EXTERNAL_UNIVERSAL},
    {"https://youtube.com/a", "https://www.youtube.com/b", WEBSIX_EXTERNAL_NONE},
    {"https://www.youtube.com/a", "https://YOUTUBE.com/b", WEBSIX_EXTERNAL_NONE},
    {"https://m.youtube.com/a", "https://youtube.com/b", WEBSIX_EXTERNAL_UNIVERSAL},
    {"https://user:pw@youtube.com/", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"https://@youtube.com/", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"https:///", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"https://youtube.com/\x01", "https://example.com/", WEBSIX_EXTERNAL_NONE},
    {"https://youtube.com/a", "about:blank", WEBSIX_EXTERNAL_UNIVERSAL},
};

int main(void) {
    char out[WEBSIX_ADDRESS_TEST_CAPACITY];
    char small[12];
    char *large;
    size_t i;
    for (i = 0; i < sizeof resolve_cases / sizeof resolve_cases[0]; ++i) {
        websix_address_kind kind = websix_address_resolve(resolve_cases[i].input, WEBSIX_SEARCH_DUCKDUCKGO, out, sizeof out);
        if (kind != resolve_cases[i].kind || strcmp(out, resolve_cases[i].output)) {
            fprintf(stderr, "resolve case %zu failed: kind %d output '%s'\n", i, (int)kind, out);
            return 1;
        }
    }
    for (i = 0; i < sizeof host_cases / sizeof host_cases[0]; ++i) {
        int found = websix_address_host(host_cases[i].url, out, sizeof out);
        if (found != host_cases[i].found || strcmp(out, host_cases[i].host)) {
            fprintf(stderr, "host case %zu failed: found %d output '%s'\n", i, found, out);
            return 1;
        }
    }
    for (i = 0; i < sizeof external_cases / sizeof external_cases[0]; ++i) {
        websix_external_kind kind = websix_address_external(external_cases[i].url, external_cases[i].page);
        if (kind != external_cases[i].kind) {
            fprintf(stderr, "external case %zu failed: kind %d\n", i, (int)kind);
            return 1;
        }
    }
    assert(websix_address_external(NULL, NULL) == WEBSIX_EXTERNAL_NONE);
    /* the longest scheme the host buffer holds is still judged, a longer one is malformed */
    large = (char *)malloc(400);
    assert(large);
    memset(large, 'a', 300);
    strcpy(large + 300, "://x");
    assert(websix_address_external(large, NULL) == WEBSIX_EXTERNAL_NONE);
    free(large);
    /* the default core is Google, an unknown value searches with it too */
    assert(websix_address_resolve("hello world", WEBSIX_SEARCH_GOOGLE, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(!strcmp(out, "https://www.google.com/search?q=hello+world"));
    assert(websix_address_resolve("a&b", (websix_search_engine)99, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(!strcmp(out, "https://www.google.com/search?q=a%26b"));
    assert(websix_address_resolve("hello world", WEBSIX_SEARCH_DUCKDUCKGO_LITE, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(strcmp(out, "https://lite.duckduckgo.com/lite/?q=hello+world") == 0);
    assert(websix_address_resolve("a&b", WEBSIX_SEARCH_DUCKDUCKGO_LITE, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(strcmp(out, "https://lite.duckduckgo.com/lite/?q=a%26b") == 0);
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_DUCKDUCKGO_LITE, out, sizeof out) == WEBSIX_ADDRESS_URL);
    assert(WEBSIX_SEARCH_GOOGLE == 0 && WEBSIX_SEARCH_DUCKDUCKGO == 1 && WEBSIX_SEARCH_YANDEX == 2);
    assert(WEBSIX_SEARCH_DUCKDUCKGO_LITE == 3 && WEBSIX_SEARCH_BING == 4 && WEBSIX_SEARCH_BING_CHINA == 5);
    assert(websix_address_resolve("北京 & tea", WEBSIX_SEARCH_BING, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(!strcmp(out, "https://www.bing.com/search?q=%E5%8C%97%E4%BA%AC+%26+tea"));
    assert(websix_address_resolve("北京 & tea", WEBSIX_SEARCH_BING_CHINA, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(!strcmp(out, "https://cn.bing.com/search?q=%E5%8C%97%E4%BA%AC+%26+tea"));
    {
        size_t length = strlen("https://www.bing.com/search?q=hello");
        assert(websix_address_resolve("hello", WEBSIX_SEARCH_BING, out, length + 1) == WEBSIX_ADDRESS_SEARCH);
        assert(!strcmp(out, "https://www.bing.com/search?q=hello"));
        assert(websix_address_resolve("hello", WEBSIX_SEARCH_BING, out, length) == WEBSIX_ADDRESS_INVALID);
    }
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_BING, out, sizeof out) == WEBSIX_ADDRESS_URL);
    assert(!strcmp(out, "https://example.com"));
    assert(websix_address_resolve("привет мир", WEBSIX_SEARCH_YANDEX, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(!strcmp(out, "https://yandex.ru/search/?text=%D0%BF%D1%80%D0%B8%D0%B2%D0%B5%D1%82+%D0%BC%D0%B8%D1%80"));
    assert(websix_address_resolve("a&b", WEBSIX_SEARCH_DUCKDUCKGO, out, sizeof out) == WEBSIX_ADDRESS_SEARCH);
    assert(!strcmp(out, "https://duckduckgo.com/?q=a%26b"));
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_GOOGLE, out, sizeof out) == WEBSIX_ADDRESS_URL);
    assert(!strcmp(out, "https://example.com"));
    /* a result that does not fit is rejected, never cut */
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_DUCKDUCKGO, small, sizeof small) == WEBSIX_ADDRESS_INVALID);
    assert(small[0] == '\0');
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_DUCKDUCKGO, small, 20 > sizeof small ? sizeof small : 20) == WEBSIX_ADDRESS_INVALID);
    assert(websix_address_resolve("hello", WEBSIX_SEARCH_DUCKDUCKGO, small, sizeof small) == WEBSIX_ADDRESS_INVALID);
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_DUCKDUCKGO, out, 20) == WEBSIX_ADDRESS_URL);
    assert(websix_address_resolve("example.com", WEBSIX_SEARCH_DUCKDUCKGO, out, 19) == WEBSIX_ADDRESS_INVALID);
    assert(websix_address_host("https://example.com", small, 12) == 1);
    assert(websix_address_host("https://example.com", small, 11) == 0);
    assert(small[0] == '\0');
    assert(websix_address_resolve(NULL, WEBSIX_SEARCH_DUCKDUCKGO, out, sizeof out) == WEBSIX_ADDRESS_INVALID);
    assert(websix_address_resolve("a.b", WEBSIX_SEARCH_DUCKDUCKGO, NULL, 10) == WEBSIX_ADDRESS_INVALID);
    assert(websix_address_resolve("a.b", WEBSIX_SEARCH_DUCKDUCKGO, out, 0) == WEBSIX_ADDRESS_INVALID);
    assert(websix_address_host(NULL, out, sizeof out) == 0);
    /* the longest address that fits is accepted, one more byte is not */
    large = malloc(WEBSIX_ADDRESS_TEST_CAPACITY + 8);
    assert(large);
    memset(large, 'a', WEBSIX_ADDRESS_TEST_CAPACITY + 7);
    memcpy(large, "http://", 7);
    large[WEBSIX_ADDRESS_TEST_CAPACITY - 1] = '\0';
    assert(websix_address_resolve(large, WEBSIX_SEARCH_DUCKDUCKGO, out, sizeof out) == WEBSIX_ADDRESS_URL);
    large[WEBSIX_ADDRESS_TEST_CAPACITY - 1] = 'a';
    large[WEBSIX_ADDRESS_TEST_CAPACITY] = '\0';
    assert(websix_address_resolve(large, WEBSIX_SEARCH_DUCKDUCKGO, out, sizeof out) == WEBSIX_ADDRESS_INVALID);
    free(large);
    puts("address: urls, searches, hosts, encoding and capacity limits passed");
    return 0;
}
