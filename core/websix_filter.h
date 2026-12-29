#ifndef WEBSIX_FILTER_H
#define WEBSIX_FILTER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the rules of the ad blocker: a subset of the syntax of Adblock Plus lists, read from text, matched against the address of a request, and element hiding rules that
   come out as a style sheet for a page.

   network rules:
       ||example.com^        the host and its subdomains (|| starts at a label of the host)
       |https://a/path       the address starts with the text, a trailing | ends it
       /ads/ban*er^          text with * for any run and ^ for a separator (not a letter, digit, _ - . %) or the end
       @@rule                an exception: a request that one matches is let through, whatever blocks it
       options after $       third-party, ~third-party, script, image, stylesheet, font, media, xmlhttprequest, subdocument, ping, websocket, other,
                             any of them with ~ in front, domain=a.com|~b.com. important and match-case are accepted and ignored
   element hiding rules:
       ##selector            hides the elements on every page
       a.com,b.com##selector the same on those sites and their subdomains, ~a.com leaves a site out
       a.com#@#selector      lets a selector that was hidden stay on that site
   a line that starts with ! or [ is a comment, a rule of another kind (regular expressions, scriptlets, $redirect, $csp, #?#) is counted as unsupported and not used.
   the sets are bounded: WEBSIX_FILTER_MAX_RULES network rules and WEBSIX_FILTER_MAX_HIDING hiding rules, a line of at most WEBSIX_FILTER_LINE_MAX bytes */

#define WEBSIX_FILTER_MAX_RULES 4000
#define WEBSIX_FILTER_MAX_HIDING 1000
#define WEBSIX_FILTER_LINE_MAX 1024
/* the longest address that is matched, the rest of a longer one is not looked at */
#define WEBSIX_FILTER_URL_MAX 2048

typedef enum {
    WEBSIX_FILTER_OTHER = 0,
    WEBSIX_FILTER_DOCUMENT,
    WEBSIX_FILTER_SUBDOCUMENT,
    WEBSIX_FILTER_SCRIPT,
    WEBSIX_FILTER_IMAGE,
    WEBSIX_FILTER_STYLESHEET,
    WEBSIX_FILTER_FONT,
    WEBSIX_FILTER_MEDIA,
    WEBSIX_FILTER_XHR,
    WEBSIX_FILTER_PING,
    WEBSIX_FILTER_WEBSOCKET
} websix_filter_type;

typedef enum {
    WEBSIX_FILTER_ADDED = 0,
    /* a blank line or a comment */
    WEBSIX_FILTER_SKIPPED,
    WEBSIX_FILTER_UNSUPPORTED,
    WEBSIX_FILTER_INVALID,
    /* the set is at its limit */
    WEBSIX_FILTER_FULL,
    WEBSIX_FILTER_NOMEM
} websix_filter_status;

typedef struct {
    size_t added;
    size_t skipped;
    size_t unsupported;
    size_t invalid;
    size_t dropped;
} websix_filter_report;

typedef struct {
    const char *url;
    size_t url_length;
    /* the host of the request and the host of the page that makes it, canonical ASCII without a port */
    const char *host;
    size_t host_length;
    const char *page_host;
    size_t page_host_length;
    websix_filter_type type;
    /* 1 when the request goes to another site than the page, 0 when it stays on it */
    int third_party;
} websix_filter_request;

typedef struct websix_filter websix_filter;

websix_filter *websix_filter_create(void);
void websix_filter_destroy(websix_filter *filter);

/* the rules that ship with the browser: ad and tracker hosts (websix_blocklist), a few address patterns and
   ad slot markers */
int websix_filter_add_builtin(websix_filter *filter);

/* one line, with or without its line break */
websix_filter_status websix_filter_add_line(websix_filter *filter, const char *line, size_t length);
/* a text of lines. the report says what became of them */
void websix_filter_add_text(websix_filter *filter, const char *text, size_t length, websix_filter_report *report);
/* sorts the host rules for lookup: call it once after the last rule is added */
void websix_filter_finish(websix_filter *filter);

size_t websix_filter_rule_count(const websix_filter *filter);
size_t websix_filter_hiding_count(const websix_filter *filter);

/* 1 when the request is blocked */
int websix_filter_blocks(const websix_filter *filter, const websix_filter_request *request);

/* the style sheet that hides elements for a page of that host, into out of capacity bytes with the
   terminator. returns the length, 0 when nothing is hidden. a sheet that does not fit is cut after the last
   whole rule */
size_t websix_filter_hiding_css(const websix_filter *filter, const char *host, size_t host_length, char *out, size_t capacity);

/* 1 when the host is the domain or a subdomain of it, ignoring case. both are canonical host names */
int websix_filter_host_in_domain(const char *host, size_t host_length, const char *domain, size_t domain_length);

#ifdef __cplusplus
}
#endif
#endif
