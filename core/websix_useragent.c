#include "websix_useragent.h"

#include <string.h>

/* the tokens are the ones the browsers send today: Chrome and Safari freeze the platform part, Chrome on Android
   sends the device as "K", and Firefox sends its release as the Gecko date 20100101 */
static const char *const preset_text[WEBSIX_USER_AGENT_PRESET_COUNT] = {
    NULL,
    "Mozilla/5.0 (iPad; CPU OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1",
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15",
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36",
    "Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Mobile Safari/537.36",
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:132.0) Gecko/20100101 Firefox/132.0"
};

const char *websix_user_agent_preset_text(int preset)
{
    if (preset < 0 || preset >= WEBSIX_USER_AGENT_PRESET_COUNT)
        return NULL;
    return preset_text[preset];
}

int websix_user_agent_preset_of(const char *text)
{
    if (!text || !*text)
        return WEBSIX_USER_AGENT_PRESET_DEFAULT;
    for (int preset = 1; preset < WEBSIX_USER_AGENT_PRESET_COUNT; preset++) {
        if (strcmp(text, preset_text[preset]) == 0)
            return preset;
    }
    return -1;
}

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

websix_user_agent_status websix_user_agent_normalize(const char *text, char *out, size_t capacity)
{
    if (out && capacity)
        out[0] = '\0';
    if (!text || !out || !capacity)
        return WEBSIX_USER_AGENT_BAD_ARGUMENT;
    const char *begin = text;
    while (is_space(*begin))
        begin++;
    size_t length = strlen(begin);
    while (length && is_space(begin[length - 1]))
        length--;
    if (!length)
        return WEBSIX_USER_AGENT_EMPTY;
    if (length > WEBSIX_USER_AGENT_MAX || length >= capacity)
        return WEBSIX_USER_AGENT_TOO_LONG;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)begin[i];
        if (c < 0x20 || c > 0x7E)
            return WEBSIX_USER_AGENT_BAD_CHARACTER;
    }
    memcpy(out, begin, length);
    out[length] = '\0';
    return WEBSIX_USER_AGENT_OK;
}

const char *websix_user_agent_platform(const char *text)
{
    if (!text)
        return NULL;
    /* Android names Linux too and Chrome on a Mac names Safari, so the more specific token goes first */
    if (strstr(text, "Android"))
        return "Linux armv81";
    if (strstr(text, "iPad"))
        return "iPad";
    if (strstr(text, "Windows"))
        return "Win32";
    if (strstr(text, "Macintosh"))
        return "MacIntel";
    if (strstr(text, "Linux") || strstr(text, "X11"))
        return "Linux x86_64";
    return NULL;
}
