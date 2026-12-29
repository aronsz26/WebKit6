#include "websix_userscript.h"

#include <ctype.h>
#include <string.h>

static int is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
}

static int lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

/* copies the text without its end marks into a field of capacity bytes, TOO_LARGE when it does not fit */
static websix_userscript_status put(char *field, size_t capacity, const char *text, size_t length)
{
    if (length >= capacity)
        return WEBSIX_USERSCRIPT_TOO_LARGE;
    memcpy(field, text, length);
    field[length] = '\0';
    return WEBSIX_USERSCRIPT_OK;
}

static websix_userscript_status add_rule(char (*rules)[WEBSIX_USERSCRIPT_PATTERN_MAX], int *count, const char *text, size_t length)
{
    if (*count >= WEBSIX_USERSCRIPT_PATTERNS)
        return WEBSIX_USERSCRIPT_TOO_MANY;
    websix_userscript_status status = put(rules[*count], WEBSIX_USERSCRIPT_PATTERN_MAX, text, length);
    if (status == WEBSIX_USERSCRIPT_OK)
        ++*count;
    return status;
}

static int key_is(const char *key, size_t key_length, const char *name)
{
    return strlen(name) == key_length && memcmp(key, name, key_length) == 0;
}

int websix_userscript_grant_supported(const char *grant)
{
    static const char *const names[] = {
        "none", "GM_addStyle", "GM_getValue", "GM_setValue", "GM_deleteValue", "GM_listValues", "GM_log", "GM_info", "GM_xmlhttpRequest",
        "unsafeWindow", "GM.getValue", "GM.setValue", "GM.deleteValue", "GM.listValues", "GM.info", "GM.xmlHttpRequest", "GM.addStyle", "GM.log"
    };
    if (!grant)
        return 0;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(grant, names[i]) == 0)
            return 1;
    }
    return 0;
}

static websix_userscript_status read_line(websix_userscript *out, const char *key, size_t key_length, const char *value, size_t value_length)
{
    if (key_is(key, key_length, "name")) {
        if (!out->name[0])
            return put(out->name, sizeof out->name, value, value_length);
    } else if (key_is(key, key_length, "namespace")) {
        if (!out->name_space[0])
            return put(out->name_space, sizeof out->name_space, value, value_length);
    } else if (key_is(key, key_length, "version")) {
        if (!out->version[0])
            return put(out->version, sizeof out->version, value, value_length);
    } else if (key_is(key, key_length, "description")) {
        if (!out->description[0])
            return put(out->description, sizeof out->description, value, value_length);
    } else if (key_is(key, key_length, "run-at")) {
        if (value_length == 14 && memcmp(value, "document-start", 14) == 0)
            out->run_at = WEBSIX_USERSCRIPT_RUN_START;
        else if ((value_length == 12 && memcmp(value, "document-end", 12) == 0) || (value_length == 13 && memcmp(value, "document-body", 13) == 0))
            out->run_at = WEBSIX_USERSCRIPT_RUN_END;
        else
            out->run_at = WEBSIX_USERSCRIPT_RUN_IDLE;
    } else if (key_is(key, key_length, "match")) {
        return add_rule(out->matches, &out->match_count, value, value_length);
    } else if (key_is(key, key_length, "include")) {
        /* a rule written between slashes is a regular expression, which this port does not run */
        if (value_length >= 2 && value[0] == '/' && value[value_length - 1] == '/') {
            ++out->regex_rules;
            return WEBSIX_USERSCRIPT_OK;
        }
        return add_rule(out->includes, &out->include_count, value, value_length);
    } else if (key_is(key, key_length, "exclude")) {
        if (value_length >= 2 && value[0] == '/' && value[value_length - 1] == '/') {
            ++out->regex_rules;
            return WEBSIX_USERSCRIPT_OK;
        }
        return add_rule(out->excludes, &out->exclude_count, value, value_length);
    } else if (key_is(key, key_length, "exclude-match")) {
        return add_rule(out->exclude_matches, &out->exclude_match_count, value, value_length);
    } else if (key_is(key, key_length, "grant")) {
        if (out->grant_count >= WEBSIX_USERSCRIPT_GRANTS)
            return WEBSIX_USERSCRIPT_TOO_MANY;
        websix_userscript_status status = put(out->grants[out->grant_count], WEBSIX_USERSCRIPT_GRANT_MAX, value, value_length);
        if (status != WEBSIX_USERSCRIPT_OK)
            return status;
        if (strcmp(out->grants[out->grant_count], "none") == 0)
            out->grant_none = 1;
        else if (!websix_userscript_grant_supported(out->grants[out->grant_count]))
            ++out->unsupported_grants;
        ++out->grant_count;
    } else if (key_is(key, key_length, "noframes")) {
        out->noframes = 1;
    } else if (key_is(key, key_length, "require")) {
        ++out->require_count;
    } else if (key_is(key, key_length, "resource")) {
        ++out->resource_count;
    }
    return WEBSIX_USERSCRIPT_OK;
}

websix_userscript_status websix_userscript_parse(const char *source, size_t length, websix_userscript *out)
{
    if (!out)
        return WEBSIX_USERSCRIPT_BAD_ARGUMENT;
    memset(out, 0, sizeof *out);
    if (!source)
        return WEBSIX_USERSCRIPT_BAD_ARGUMENT;
    if (length > WEBSIX_USERSCRIPT_SOURCE_MAX)
        return WEBSIX_USERSCRIPT_TOO_LARGE;
    /* a script that begins with a byte order mark is the same script */
    if (length >= 3 && (unsigned char)source[0] == 0xEF && (unsigned char)source[1] == 0xBB && (unsigned char)source[2] == 0xBF) {
        source += 3;
        length -= 3;
    }
    size_t window = length < WEBSIX_USERSCRIPT_HEADER_WINDOW ? length : WEBSIX_USERSCRIPT_HEADER_WINDOW;
    size_t position = 0;
    int inside = 0, found = 0, closed = 0;
    while (position < window && !closed) {
        size_t end = position;
        while (end < length && source[end] != '\n')
            end++;
        const char *line = source + position;
        size_t line_length = end - position;
        position = end < length ? end + 1 : length;
        size_t i = 0;
        while (i < line_length && is_blank(line[i]))
            i++;
        if (i + 2 > line_length || line[i] != '/' || line[i + 1] != '/')
            continue;
        i += 2;
        while (i < line_length && is_blank(line[i]))
            i++;
        size_t rest = line_length - i;
        if (!inside) {
            if (rest >= 14 && memcmp(line + i, "==UserScript==", 14) == 0) {
                inside = 1;
                found = 1;
            }
            continue;
        }
        if (rest >= 15 && memcmp(line + i, "==/UserScript==", 15) == 0) {
            closed = 1;
            continue;
        }
        if (i >= line_length || line[i] != '@')
            continue;
        i++;
        size_t key_start = i;
        while (i < line_length && !is_blank(line[i]))
            i++;
        size_t key_length = i - key_start;
        /* a localized key, @name:ru, is not the name */
        for (size_t k = 0; k < key_length; k++) {
            if (line[key_start + k] == ':') {
                key_length = 0;
                break;
            }
        }
        while (i < line_length && is_blank(line[i]))
            i++;
        size_t value_end = line_length;
        while (value_end > i && is_blank(line[value_end - 1]))
            value_end--;
        if (!key_length)
            continue;
        websix_userscript_status status = read_line(out, line + key_start, key_length, line + i, value_end - i);
        if (status != WEBSIX_USERSCRIPT_OK)
            return status;
    }
    if (!found || !closed)
        return WEBSIX_USERSCRIPT_NO_BLOCK;
    if (!out->name[0])
        return WEBSIX_USERSCRIPT_NO_NAME;
    if (!out->grant_count)
        out->grant_none = 1;
    return WEBSIX_USERSCRIPT_OK;
}

/* a glob where * stands for any run of characters and ? for one, ASCII case ignored when fold is set. the walk keeps the place of the last * so it takes no
   more than the product of the two lengths */
static int glob_matches(const char *pattern, const char *text, int fold)
{
    const char *star = NULL, *mark = NULL;
    while (*text) {
        if (*pattern == '*') {
            star = pattern++;
            mark = text;
        } else if (*pattern == '?' || (*pattern && (fold ? lower((unsigned char)*pattern) == lower((unsigned char)*text) : *pattern == *text))) {
            pattern++;
            text++;
        } else if (star) {
            pattern = star + 1;
            text = ++mark;
        } else {
            return 0;
        }
    }
    while (*pattern == '*')
        pattern++;
    return *pattern == '\0';
}

typedef struct {
    int https;
    char host[256];
    const char *path;
} parsed_url;

/* http and https addresses only; host is lower case, without user, port or a trailing dot. path is the rest up to the fragment, "/" at least */
static int prefix_ci(const char *text, const char *prefix)
{
    while (*prefix) {
        if (lower((unsigned char)*text) != *prefix)
            return 0;
        text++;
        prefix++;
    }
    return 1;
}

static int parse_url(const char *url, char *path_buffer, size_t path_capacity, parsed_url *out)
{
    size_t start;
    if (prefix_ci(url, "https://")) {
        out->https = 1;
        start = 8;
    } else if (prefix_ci(url, "http://")) {
        out->https = 0;
        start = 7;
    } else {
        return 0;
    }
    size_t i = start;
    while (url[i] && url[i] != '/' && url[i] != '?' && url[i] != '#')
        i++;
    size_t authority_length = i - start;
    const char *authority = url + start;
    const char *at = NULL;
    for (size_t k = 0; k < authority_length; k++) {
        if (authority[k] == '@')
            at = authority + k;
    }
    if (at) {
        authority_length -= (size_t)(at + 1 - authority);
        authority = at + 1;
    }
    size_t host_length = authority_length;
    if (host_length && authority[0] == '[') {
        const char *close = memchr(authority, ']', authority_length);
        if (!close)
            return 0;
        host_length = (size_t)(close + 1 - authority);
    } else {
        for (size_t k = 0; k < authority_length; k++) {
            if (authority[k] == ':') {
                host_length = k;
                break;
            }
        }
    }
    while (host_length && authority[host_length - 1] == '.')
        host_length--;
    if (!host_length || host_length >= sizeof out->host)
        return 0;
    for (size_t k = 0; k < host_length; k++)
        out->host[k] = (char)lower((unsigned char)authority[k]);
    out->host[host_length] = '\0';
    size_t path_length = 0;
    const char *path = url + i;
    while (path[path_length] && path[path_length] != '#')
        path_length++;
    if (path_length && path[0] == '?') {
        if (path_length + 1 >= path_capacity)
            return 0;
        path_buffer[0] = '/';
        memcpy(path_buffer + 1, path, path_length);
        path_buffer[path_length + 1] = '\0';
    } else if (path_length) {
        if (path_length >= path_capacity)
            return 0;
        memcpy(path_buffer, path, path_length);
        path_buffer[path_length] = '\0';
    } else {
        path_buffer[0] = '/';
        path_buffer[1] = '\0';
    }
    out->path = path_buffer;
    return 1;
}

/* <scheme>://<host><path> of the match patterns: the scheme is *, http or https, the host is *, *.suffix (the suffix itself and its
   subdomains) or one name, the path is a glob over the path and the query */
static int match_pattern(const char *pattern, const parsed_url *url)
{
    if (strcmp(pattern, "<all_urls>") == 0)
        return 1;
    const char *separator = strstr(pattern, "://");
    if (!separator)
        return 0;
    size_t scheme_length = (size_t)(separator - pattern);
    int any_scheme = scheme_length == 1 && pattern[0] == '*';
    int scheme_https = scheme_length == 5 && prefix_ci(pattern, "https");
    int scheme_http = scheme_length == 4 && prefix_ci(pattern, "http");
    if (!any_scheme && !scheme_http && !scheme_https)
        return 0;
    if (!any_scheme && scheme_https != url->https)
        return 0;
    const char *host = separator + 3;
    const char *slash = strchr(host, '/');
    if (!slash)
        return 0;
    size_t host_length = (size_t)(slash - host);
    for (size_t k = 0; k < host_length; k++) {
        if (host[k] == ':') {
            host_length = k;
            break;
        }
    }
    if (!host_length)
        return 0;
    if (host_length == 1 && host[0] == '*') {
        /* any host */
    } else if (host_length > 2 && host[0] == '*' && host[1] == '.') {
        const char *suffix = host + 2;
        size_t suffix_length = host_length - 2;
        size_t have = strlen(url->host);
        if (have < suffix_length)
            return 0;
        for (size_t k = 0; k < suffix_length; k++) {
            if (url->host[have - suffix_length + k] != lower((unsigned char)suffix[k]))
                return 0;
        }
        if (have != suffix_length && url->host[have - suffix_length - 1] != '.')
            return 0;
    } else {
        if (strlen(url->host) != host_length)
            return 0;
        for (size_t k = 0; k < host_length; k++) {
            if (url->host[k] != lower((unsigned char)host[k]))
                return 0;
        }
    }
    return glob_matches(slash, url->path, 0);
}

int websix_userscript_matches(const websix_userscript *script, const char *url)
{
    if (!script || !url)
        return 0;
    size_t length = 0;
    while (url[length] && url[length] != '#')
        length++;
    if (length == 0 || length >= WEBSIX_USERSCRIPT_URL_MAX)
        return 0;
    char address[WEBSIX_USERSCRIPT_URL_MAX];
    memcpy(address, url, length);
    address[length] = '\0';
    char path[WEBSIX_USERSCRIPT_URL_MAX + 2];
    parsed_url parsed;
    if (!parse_url(address, path, sizeof path, &parsed))
        return 0;
    for (int i = 0; i < script->exclude_match_count; i++) {
        if (match_pattern(script->exclude_matches[i], &parsed))
            return 0;
    }
    for (int i = 0; i < script->exclude_count; i++) {
        if (glob_matches(script->excludes[i], address, 1))
            return 0;
    }
    for (int i = 0; i < script->match_count; i++) {
        if (match_pattern(script->matches[i], &parsed))
            return 1;
    }
    for (int i = 0; i < script->include_count; i++) {
        if (glob_matches(script->includes[i], address, 1))
            return 1;
    }
    return 0;
}

void websix_userscript_id(const websix_userscript *script, char *id, size_t capacity)
{
    static const char digits[] = "0123456789abcdef";
    if (!id || !capacity)
        return;
    id[0] = '\0';
    if (!script || capacity < WEBSIX_USERSCRIPT_ID_LENGTH + 1)
        return;
    uint64_t hash = 1469598103934665603ULL;
    const char *parts[2] = { script->name_space, script->name };
    for (int part = 0; part < 2; part++) {
        for (const unsigned char *c = (const unsigned char *)parts[part]; *c; c++) {
            hash ^= *c;
            hash *= 1099511628211ULL;
        }
        /* the separator keeps "ab" + "c" apart from "a" + "bc" */
        hash ^= 0;
        hash *= 1099511628211ULL;
    }
    for (int i = 0; i < WEBSIX_USERSCRIPT_ID_LENGTH; i++)
        id[i] = digits[(hash >> (60 - 4 * i)) & 0xF];
    id[WEBSIX_USERSCRIPT_ID_LENGTH] = '\0';
}
