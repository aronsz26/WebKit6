#include "websix_useragent.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *input;
    websix_user_agent_status status;
    const char *output;
} normalize_case;

static const normalize_case normalize_cases[] = {
    {"Mozilla/5.0 test", WEBSIX_USER_AGENT_OK, "Mozilla/5.0 test"},
    {"  Mozilla/5.0 test \t\n", WEBSIX_USER_AGENT_OK, "Mozilla/5.0 test"},
    {"a", WEBSIX_USER_AGENT_OK, "a"},
    {"", WEBSIX_USER_AGENT_EMPTY, ""},
    {" \t\r\n ", WEBSIX_USER_AGENT_EMPTY, ""},
    {"line\r\nInjected: 1", WEBSIX_USER_AGENT_BAD_CHARACTER, ""},
    {"line\nbreak", WEBSIX_USER_AGENT_BAD_CHARACTER, ""},
    {"tab\tinside", WEBSIX_USER_AGENT_BAD_CHARACTER, ""},
    {"nul-less \x7f", WEBSIX_USER_AGENT_BAD_CHARACTER, ""},
    {"\xd0\xbf\xd1\x80\xd0\xb8", WEBSIX_USER_AGENT_BAD_CHARACTER, ""},
};

typedef struct {
    const char *text;
    const char *platform;
} platform_case;

static const platform_case platform_cases[] = {
    {"Mozilla/5.0 (Windows NT 10.0; Win64; x64) Chrome/130.0.0.0", "Win32"},
    {"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) Safari/605.1.15", "MacIntel"},
    {"Mozilla/5.0 (Linux; Android 10; K) Chrome/130.0.0.0 Mobile Safari/537.36", "Linux armv81"},
    {"Mozilla/5.0 (iPad; CPU OS 18_0 like Mac OS X) Safari/604.1", "iPad"},
    {"Mozilla/5.0 (X11; Linux x86_64) Firefox/132.0", "Linux x86_64"},
    {"Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) Safari/604.1", NULL},
    {"curl/8.0", NULL},
    {"", NULL},
};

static void check_normalize(void)
{
    char out[WEBSIX_USER_AGENT_MAX + 1];
    for (size_t i = 0; i < sizeof normalize_cases / sizeof normalize_cases[0]; i++) {
        memset(out, 'x', sizeof out);
        websix_user_agent_status status = websix_user_agent_normalize(normalize_cases[i].input, out, sizeof out);
        if (status != normalize_cases[i].status || strcmp(out, normalize_cases[i].output)) {
            fprintf(stderr, "normalize case %zu: status %d out \"%s\"\n", i, (int)status, out);
            assert(0);
        }
    }
}

static void check_limits(void)
{
    char text[WEBSIX_USER_AGENT_MAX + 8];
    char out[WEBSIX_USER_AGENT_MAX + 1];
    memset(text, 'a', sizeof text);
    text[WEBSIX_USER_AGENT_MAX] = '\0';
    assert(websix_user_agent_normalize(text, out, sizeof out) == WEBSIX_USER_AGENT_OK);
    assert(strlen(out) == WEBSIX_USER_AGENT_MAX);
    text[WEBSIX_USER_AGENT_MAX] = 'a';
    text[WEBSIX_USER_AGENT_MAX + 1] = '\0';
    assert(websix_user_agent_normalize(text, out, sizeof out) == WEBSIX_USER_AGENT_TOO_LONG);
    assert(out[0] == '\0');
    /* white space does not count against the limit */
    memset(text, 'a', sizeof text);
    text[0] = ' ';
    text[WEBSIX_USER_AGENT_MAX + 1] = '\0';
    assert(websix_user_agent_normalize(text, out, sizeof out) == WEBSIX_USER_AGENT_OK);
    /* a buffer one byte short of text and end mark is refused, not cut */
    char small[5];
    assert(websix_user_agent_normalize("abcde", small, sizeof small) == WEBSIX_USER_AGENT_TOO_LONG);
    assert(small[0] == '\0');
    assert(websix_user_agent_normalize("abcd", small, sizeof small) == WEBSIX_USER_AGENT_OK);
    assert(!strcmp(small, "abcd"));
    assert(websix_user_agent_normalize(NULL, out, sizeof out) == WEBSIX_USER_AGENT_BAD_ARGUMENT);
    assert(websix_user_agent_normalize("a", NULL, 8) == WEBSIX_USER_AGENT_BAD_ARGUMENT);
    assert(websix_user_agent_normalize("a", out, 0) == WEBSIX_USER_AGENT_BAD_ARGUMENT);
}

static void check_presets(void)
{
    char out[WEBSIX_USER_AGENT_MAX + 1];
    assert(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_DEFAULT) == NULL);
    assert(websix_user_agent_preset_text(-1) == NULL);
    assert(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_COUNT) == NULL);
    assert(websix_user_agent_preset_of(NULL) == WEBSIX_USER_AGENT_PRESET_DEFAULT);
    assert(websix_user_agent_preset_of("") == WEBSIX_USER_AGENT_PRESET_DEFAULT);
    assert(websix_user_agent_preset_of("Mozilla/5.0 typed by hand") == -1);
    for (int preset = 1; preset < WEBSIX_USER_AGENT_PRESET_COUNT; preset++) {
        const char *text = websix_user_agent_preset_text(preset);
        assert(text);
        /* every preset passes its own check unchanged and is found again by its text */
        assert(websix_user_agent_normalize(text, out, sizeof out) == WEBSIX_USER_AGENT_OK);
        assert(!strcmp(out, text));
        assert(websix_user_agent_preset_of(text) == preset);
        assert(strlen(text) <= WEBSIX_USER_AGENT_MAX);
    }
}

static void check_platform(void)
{
    for (size_t i = 0; i < sizeof platform_cases / sizeof platform_cases[0]; i++) {
        const char *platform = websix_user_agent_platform(platform_cases[i].text);
        if (platform_cases[i].platform ? !platform || strcmp(platform, platform_cases[i].platform) : platform != NULL) {
            fprintf(stderr, "platform case %zu: \"%s\"\n", i, platform ? platform : "(null)");
            assert(0);
        }
    }
    assert(websix_user_agent_platform(NULL) == NULL);
    /* the presets read as the device they name */
    assert(!strcmp(websix_user_agent_platform(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_SAFARI_IPAD)), "iPad"));
    assert(!strcmp(websix_user_agent_platform(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_SAFARI_MAC)), "MacIntel"));
    assert(!strcmp(websix_user_agent_platform(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_CHROME_WINDOWS)), "Win32"));
    assert(!strcmp(websix_user_agent_platform(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_CHROME_ANDROID)), "Linux armv81"));
    assert(!strcmp(websix_user_agent_platform(websix_user_agent_preset_text(WEBSIX_USER_AGENT_PRESET_FIREFOX_WINDOWS)), "Win32"));
}

int main(void)
{
    check_normalize();
    check_limits();
    check_presets();
    check_platform();
    puts("useragent ok");
    return 0;
}
