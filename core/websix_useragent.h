#ifndef WEBSIX_USERAGENT_H
#define WEBSIX_USERAGENT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the longest user agent the core takes, the end mark not counted. a header line of a request has to stay small */
#define WEBSIX_USER_AGENT_MAX 512

typedef enum {
    WEBSIX_USER_AGENT_OK,
    /* nothing but white space */
    WEBSIX_USER_AGENT_EMPTY,
    WEBSIX_USER_AGENT_TOO_LONG,
    /* a byte outside 0x20 to 0x7E: a line break would split the header, a byte over 0x7F is not a header value */
    WEBSIX_USER_AGENT_BAD_CHARACTER,
    /* a null pointer or a buffer that cannot hold the text and its end mark */
    WEBSIX_USER_AGENT_BAD_ARGUMENT
} websix_user_agent_status;

typedef enum {
    /* the user agent of the port, the preset has no text */
    WEBSIX_USER_AGENT_PRESET_DEFAULT,
    WEBSIX_USER_AGENT_PRESET_SAFARI_IPAD,
    WEBSIX_USER_AGENT_PRESET_SAFARI_MAC,
    WEBSIX_USER_AGENT_PRESET_CHROME_WINDOWS,
    WEBSIX_USER_AGENT_PRESET_CHROME_ANDROID,
    WEBSIX_USER_AGENT_PRESET_FIREFOX_WINDOWS,
    WEBSIX_USER_AGENT_PRESET_COUNT
} websix_user_agent_preset;

/* the text of a preset, NULL for the default and for an index out of range */
const char *websix_user_agent_preset_text(int preset);

/* the index of the preset whose text is the given one, WEBSIX_USER_AGENT_PRESET_DEFAULT for an empty or null text,
   -1 for any other text (a user agent typed by hand) */
int websix_user_agent_preset_of(const char *text);

/* copies the text without the white space around it into out, which holds capacity bytes. out is empty unless the
   status is OK. the text is never cut */
websix_user_agent_status websix_user_agent_normalize(const char *text, char *out, size_t capacity);

/* the navigator.platform a page of this browser reads: Win32, MacIntel, "Linux armv81" for Android, iPad, "Linux
   x86_64", NULL when the text names no other device than the phone of the port */
const char *websix_user_agent_platform(const char *text);

#ifdef __cplusplus
}
#endif

#endif
