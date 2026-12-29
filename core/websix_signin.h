#ifndef WEBSIX_SIGNIN_H
#define WEBSIX_SIGNIN_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* another app asks WebSix to sign a person in on a site: websix-auth://start?url=...&callback=...&until=...
   &cookie=...&state=... (every value percent-encoded). WebSix opens url in a private tab and, once the
   end condition holds, opens callback with the answer appended */

#define WEBSIX_SIGNIN_URL_CAP 2048
#define WEBSIX_SIGNIN_CALLBACK_CAP 256
#define WEBSIX_SIGNIN_COOKIE_NAME_CAP 128
#define WEBSIX_SIGNIN_STATE_CAP 256
/* the longest answer the caller should allow for, a larger one is refused by websix_signin_result */
#define WEBSIX_SIGNIN_RESULT_CAP 32768

typedef enum {
    WEBSIX_SIGNIN_OK,
    /* the address is not a websix-auth one, another handler may take it */
    WEBSIX_SIGNIN_NOT_SIGNIN,
    /* wrong path, a repeated or oversized field, a bad escape or a control byte */
    WEBSIX_SIGNIN_MALFORMED,
    /* url is missing, not http or https, has credentials, or already satisfies until */
    WEBSIX_SIGNIN_BAD_URL,
    /* callback is missing, has no scheme, a fragment, or a scheme that a page or WebSix itself owns */
    WEBSIX_SIGNIN_BAD_CALLBACK,
    /* neither until nor cookie, nothing would end the sign in */
    WEBSIX_SIGNIN_NO_END,
    /* until is not an http or https address, or cookie is not a cookie name */
    WEBSIX_SIGNIN_BAD_END
} websix_signin_status;

typedef struct {
    char url[WEBSIX_SIGNIN_URL_CAP];
    char callback[WEBSIX_SIGNIN_CALLBACK_CAP];
    /* the sign in ends when the page address starts with this, empty for no such condition */
    char until[WEBSIX_SIGNIN_URL_CAP];
    /* or when the cookies for the page include a cookie of this name with a value, empty for none */
    char cookie[WEBSIX_SIGNIN_COOKIE_NAME_CAP];
    char state[WEBSIX_SIGNIN_STATE_CAP];
    unsigned char public_key[32];
    int encrypted;
    int oauth;
} websix_signin_request;

typedef enum {
    WEBSIX_SIGNIN_DONE,
    /* the person closed the tab before the end condition */
    WEBSIX_SIGNIN_CANCELLED,
    /* the end condition held but the cookies did not fit the answer */
    WEBSIX_SIGNIN_TOO_LARGE
} websix_signin_outcome;

/* out is zeroed first and holds a request only when the status is OK */
websix_signin_status websix_signin_parse(const char *link, websix_signin_request *out);

/* only the state bound to the private tab can finish its SoundCloud handoff */
int websix_signin_oauth_return(const char *url, const char *state);

/* 1 when the page address, or the cookie header the page would send (name=value; name=value), ends the sign in */
int websix_signin_finished(const websix_signin_request *request, const char *page_url, const char *cookie_header);

/* the address to open for the caller: callback, then status=done|cancelled|too_large, url, cookies and state
   (each percent-encoded, empty ones left out). returns the length, 0 when it does not fit capacity, out is
   empty then. page_url and cookie_header may be NULL, CANCELLED and TOO_LARGE carry no cookies */
size_t websix_signin_result(const websix_signin_request *request, websix_signin_outcome outcome, const char *page_url,
                            const char *cookie_header, char *out, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
