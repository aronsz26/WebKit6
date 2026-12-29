#ifndef WEBSIX_USERSCRIPT_H
#define WEBSIX_USERSCRIPT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* user scripts in the format of Tampermonkey and Greasemonkey: a .user.js file with a metadata block
   // ==UserScript== ... // ==/UserScript== of lines "// @key value" */

/* the longest source the core takes, and how far into the file the metadata block may start */
#define WEBSIX_USERSCRIPT_SOURCE_MAX (1024 * 1024)
#define WEBSIX_USERSCRIPT_HEADER_WINDOW (64 * 1024)
#define WEBSIX_USERSCRIPT_PATTERN_MAX 512
#define WEBSIX_USERSCRIPT_PATTERNS 32
#define WEBSIX_USERSCRIPT_GRANTS 24
#define WEBSIX_USERSCRIPT_GRANT_MAX 48
#define WEBSIX_USERSCRIPT_URL_MAX 4096
#define WEBSIX_USERSCRIPTS_MAX 64
#define WEBSIX_USERSCRIPT_ID_LENGTH 16
#define WEBSIX_USERSCRIPT_KEY_MAX 512
#define WEBSIX_USERSCRIPT_VALUE_MAX (256 * 1024)
#define WEBSIX_USERSCRIPT_VALUES_MAX 1000

typedef enum {
    WEBSIX_USERSCRIPT_OK,
    /* no "// ==UserScript==" line near the top of the file */
    WEBSIX_USERSCRIPT_NO_BLOCK,
    /* the block has no @name, or it is empty */
    WEBSIX_USERSCRIPT_NO_NAME,
    /* a value or the source does not fit its limit, nothing is cut */
    WEBSIX_USERSCRIPT_TOO_LARGE,
    /* more rules or grants than the limit */
    WEBSIX_USERSCRIPT_TOO_MANY,
    /* a null pointer, a buffer without room, a directory or an id that is not usable */
    WEBSIX_USERSCRIPT_BAD_ARGUMENT,
    /* the file system refused: the status of the system call is in errno */
    WEBSIX_USERSCRIPT_SYSTEM,
    /* no script with this id, or no value with this key */
    WEBSIX_USERSCRIPT_MISSING,
    /* the library already holds the most scripts it takes */
    WEBSIX_USERSCRIPT_FULL
} websix_userscript_status;

typedef enum {
    /* after the document is parsed, Tampermonkey's default */
    WEBSIX_USERSCRIPT_RUN_IDLE,
    /* before any script of the page */
    WEBSIX_USERSCRIPT_RUN_START,
    /* when the document is parsed (document-end and document-body) */
    WEBSIX_USERSCRIPT_RUN_END
} websix_userscript_run_at;

typedef struct {
    char name[128];
    char name_space[256];
    char version[48];
    char description[256];
    int run_at;
    /* "@grant none" or no @grant at all: the script runs in the page and sees its variables, with no GM API */
    int grant_none;
    int noframes;
    int grant_count;
    char grants[WEBSIX_USERSCRIPT_GRANTS][WEBSIX_USERSCRIPT_GRANT_MAX];
    /* grants this port has no function for, @require and @resource lines, and @include rules written as /regular expressions/. a script with
       any of them still runs, the part that needs them does not work */
    int unsupported_grants;
    int require_count;
    int resource_count;
    int regex_rules;
    int match_count;
    char matches[WEBSIX_USERSCRIPT_PATTERNS][WEBSIX_USERSCRIPT_PATTERN_MAX];
    int include_count;
    char includes[WEBSIX_USERSCRIPT_PATTERNS][WEBSIX_USERSCRIPT_PATTERN_MAX];
    int exclude_count;
    char excludes[WEBSIX_USERSCRIPT_PATTERNS][WEBSIX_USERSCRIPT_PATTERN_MAX];
    int exclude_match_count;
    char exclude_matches[WEBSIX_USERSCRIPT_PATTERNS][WEBSIX_USERSCRIPT_PATTERN_MAX];
} websix_userscript;

/* reads the metadata block of a source. out is cleared first and holds what was read before an error */
websix_userscript_status websix_userscript_parse(const char *source, size_t length, websix_userscript *out);

/* 1 for a grant this port provides: GM_addStyle, GM_getValue, GM_setValue, GM_deleteValue, GM_listValues, GM_log, GM_info, GM_xmlhttpRequest,
   unsafeWindow, the GM.* promise forms of them, and none */
int websix_userscript_grant_supported(const char *grant);

/* 1 when the script runs on the address: some @match or @include rule fits it and no @exclude or @exclude-match does. only http and https
   addresses are matched, the fragment is not part of the address */
int websix_userscript_matches(const websix_userscript *script, const char *url);

/* the library: a directory of <id>.user.js files, the id is 16 hex digits of the name and namespace. <id>.off is next to a script that is turned
   off. the values of GM_setValue are in <id>.values/ */
typedef struct {
    char id[WEBSIX_USERSCRIPT_ID_LENGTH + 1];
    char name[128];
    char version[48];
    char description[256];
    int enabled;
    int run_at;
    int grant_none;
    /* rules to match an address: @match and @include lines */
    int rule_count;
    int unsupported;
} websix_userscript_item;

/* the id a script gets: the same name and namespace give the same id, so installing again replaces it */
void websix_userscript_id(const websix_userscript *script, char *id, size_t capacity);

/* checks the source and writes it into dir as <id>.user.js (a script with that id is replaced, its off mark and its values are kept). id gets
   the id of the script. dir is made when it does not exist */
websix_userscript_status websix_userscripts_install(const char *dir, const char *source, size_t length, char *id, size_t capacity);

/* fills items with the scripts of the library, at most max of them, newest name last is not promised. returns the number or -1 when the
   directory cannot be read (a directory that does not exist holds none) */
int websix_userscripts_list(const char *dir, websix_userscript_item *items, int max);

websix_userscript_status websix_userscripts_set_enabled(const char *dir, const char *id, int enabled);

/* removes the script, its off mark and its values */
websix_userscript_status websix_userscripts_remove(const char *dir, const char *id);

/* the source of a script as a malloc'd text of length bytes (free it), NULL when there is none */
char *websix_userscripts_read(const char *dir, const char *id, size_t *length);

/* the values of one script. a value is the JSON text the page side made of it. get copies into out (capacity bytes, end mark included) and
   gives the length, TOO_LARGE when it does not fit */
websix_userscript_status websix_userscripts_value_get(const char *dir, const char *id, const char *key, char *out, size_t capacity, size_t *length);
websix_userscript_status websix_userscripts_value_set(const char *dir, const char *id, const char *key, const char *value, size_t length);
websix_userscript_status websix_userscripts_value_delete(const char *dir, const char *id, const char *key);
/* the keys, each ended by a new line, in out. returns the number of keys, -1 on failure, and the status of a text that did not fit is TOO_LARGE
   in *status */
int websix_userscripts_value_keys(const char *dir, const char *id, char *out, size_t capacity, websix_userscript_status *status);

#ifdef __cplusplus
}
#endif

#endif
