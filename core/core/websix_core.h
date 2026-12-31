#ifndef WEBSIX_CORE_H
#define WEBSIX_CORE_H

#include "websix_types.h"
#include "websix_scene.h"
#include <stddef.h>
#include "../websix_hls.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* WebCore runs on one thread for the whole process so a busy page never stops the caller. every call may come
   from one interface thread. calls that change the page return at once and the result shows in state, status
   and picture a moment later, pictures come from websix_core_tick, which never waits */
typedef struct websix_core websix_core;
/* called on the core thread with plain text valid for the duration of the call */
void websix_set_clipboard_writer(void (*writer)(const char *bytes, size_t length));
typedef enum { WEBSIX_LOAD_IDLE, WEBSIX_LOAD_LOADING, WEBSIX_LOAD_COMPLETE, WEBSIX_LOAD_FAILED } websix_load_state;
typedef enum { WEBSIX_PAGE_ERROR_OTHER, WEBSIX_PAGE_ERROR_DNS, WEBSIX_PAGE_ERROR_CONNECTION, WEBSIX_PAGE_ERROR_TIMEOUT, WEBSIX_PAGE_ERROR_TLS, WEBSIX_PAGE_ERROR_INTERRUPTED, WEBSIX_PAGE_ERROR_CERTIFICATE } websix_page_error;
websix_page_error websix_core_page_error(websix_core *core);
/* after WEBSIX_PAGE_ERROR_CERTIFICATE: the address that was refused */
const char *websix_core_refused_address(websix_core *core);
/* the person goes on to a server whose certificate does not check out. holds for the certificate it showed and until the process ends,
   0 when none was seen there */
int websix_accept_certificate(const char *address);
/* what the phone is: the core sizes its caches, tiles and decoding threads from it */
typedef struct {
    unsigned cores;
    unsigned memory_mb;
} websix_device;
/* WEBSIX_DEVICE_CORES and WEBSIX_DEVICE_MEMORY_MB override what the system reports, for testing the smaller profiles */
void websix_device_info(websix_device *device);
/* call before UIApplicationMain: ios permits one MAP_JIT region, system framework startup can reserve it first */
void websix_initialize_javascript(void);
/* before websix_initialize_javascript: 0 keeps scripts out of the jit for this run, as WEBSIX_NO_JIT does.
   the jit is chosen once while JavaScriptCore starts, so a later change counts at the next launch */
void websix_set_jit_requested(int enabled);
typedef struct {
    /* the build has a jit for this cpu */
    int compiled;
    /* what the setting asked for in this run, and whether WEBSIX_NO_JIT in the environment forced it off */
    int requested;
    int forced_off;
    /* what JavaScriptCore runs after it started: baseline jit, dfg tier and regexp jit. a phone that refuses
       executable memory turns them off again while the allocator starts, so active can be 0 with requested 1 */
    int active;
    int dfg;
    int regexp;
    /* 1 when the dfg tier compiles on a thread of its own, 0 when it compiles on the thread that runs the script (the default on armv7) */
    int concurrent;
    /* 1 when the optimizing compiler may run (arm64 phones with 1.7 GB or more), 0 when it is not built or the memory is short */
    int ftl;
    /* the jit executable memory: bytes committed to compiled code and the pool size (0 when the jit is not
       running). a pool that fills leaves the rest of the functions in the interpreter, silently */
    unsigned long long pool_used;
    unsigned long long pool_size;
} websix_jit_info;
void websix_jit_info_read(websix_jit_info *info);

/* what the user chose in the settings, for every page of the process */
typedef struct {
    /* 0 turns the scripts of pages off */
    int javascript;
    /* the size of page text in percent, 50 to 200 */
    int text_zoom_percent;
    /* 1 refuses cookies of sites other than the page unless they already have some */
    int block_third_party_cookies;
    /* 1 asks pages for fewer animations and runs their animation frames at 30 a second */
    int reduce_motion;
    /* 0 draws pages with the fonts of the system instead of the fonts the sites send */
    int web_fonts;
    /* 1 tells pages that the user prefers a dark appearance, sites that support it switch their colors */
    int dark_appearance;
    /* 0 leaves WebGL out of pages (getContext('webgl') answers null), 1 gives them contexts over the OpenGL
       ES of the system. the interface always turns it on */
    int webgl;
    /* 1 offers a link a person followed to the other apps first: addresses with a scheme of another app (tg:,
       mailto:, tel:) and, on a system that has universal links, addresses of other sites that an installed app
       claims. the interface takes them with websix_core_take_external. 0 leaves every navigation to the page, the
       headless runner never has an interface to answer. the interface turns it on */
    int external_links;
} websix_options;
/* applies at once to open pages and later ones. defaults: scripts on, 100 percent, cookies of all sites,
   motion as sites want, web fonts loaded, WebGL on */
void websix_set_options(const websix_options *options);
/* 1 paints tiles at one pixel for each point, the default keeps the screen scale while loading and scrolling */
void websix_set_economy_raster(int enabled);
/* 1 while tiles are out of date or at a lower scale than the page wants, so the picture is not final yet */
int websix_core_painting(websix_core *core);
/* the headless snapshot api flattens layer scenes into horizontal tiles; the native interface takes scenes directly */
#define WEBSIX_MAX_TILES 24
typedef struct {
    const uint8_t *pixels;
    size_t row_bytes;
    unsigned width;
    unsigned height;
    /* the top edge of the tile in the page, in points */
    int document_y;
    /* pixels for each point of this tile */
    float scale;
} websix_tile;
typedef struct {
    websix_tile tiles[WEBSIX_MAX_TILES];
    unsigned count;
} websix_frame;

/* waits until the core exists, the first call also starts the core thread */
websix_core *websix_core_create(const char *fonts, const char *roots, char *error, size_t capacity);
/* the file of root certificates for every request from now on (page loads and translation); the file must stay while requests use it.
   a path the core cannot read is ignored */
void websix_core_set_roots(const char *roots);
void websix_core_destroy(websix_core *core);
/* transfers ownership to the core thread, no calls may use core after this returns */
void websix_core_destroy_async(websix_core *core);
/* keeps a completed page in memory with tasks and loading suspended and raster pixels dropped. returns 0 if a
   load, media, popup, authentication question or open indexeddb connection or request prevents it. waits for
   the core thread, repeated suspend and resume calls do not nest */
int websix_core_set_suspended(websix_core *core, int suspended);
/* the same without waiting: parked is 0 until the core thread came to it, then 1, or -1 when the page cannot rest */
void websix_core_park(websix_core *core);
int websix_core_parked(websix_core *core);
void websix_core_unpark(websix_core *core);
/* 0 for a tab nobody sees that still loads: no frames, slow timers. unpark ends it as well */
void websix_core_set_visible(websix_core *core, int visible);
/* a user-opened window, with its opener kept by WebCore. the caller owns it and must destroy it */
websix_core *websix_core_take_popup(websix_core *core);
/* a link the page wants another app to open, set by a tap, a click handler or a link the person followed. copies
   the address (at most capacity - 1 bytes, an address that does not fit is dropped) and returns 1, or returns 0
   when there is none. universal is 1 for an http or https address of another site: the page waits, the interface
   must answer with websix_core_answer_external. universal is 0 for a scheme of another app, the page has
   dropped the navigation and no answer is expected */
/* arm only the private sign in tab for its matching OAuth redirect */
void websix_core_expect_oauth(websix_core *core, const char *state);
int websix_core_take_external(websix_core *core, char *url, size_t capacity, int *universal);
/* the answer for a universal link: 1 when an app opened it, so the page stays, 0 to load it in the page. an answer
   when no link waits (the page moved on, stopped or closed meanwhile) does nothing */
void websix_core_answer_external(websix_core *core, int opened);
/* for an interface that has to be asked before the page goes anywhere, as the delegate of a UIWebView is: every new address of the main frame, a
   redirect included, waits as a universal link does. a history step, a reload and a jump inside the page do not wait. kind says what
   the last address taken was. a scheme of another app comes from every frame and without a tap then, as WEBSIX_NAVIGATION_OTHER, the pages of
   many apps speak to them that way */
typedef enum { WEBSIX_NAVIGATION_LINK, WEBSIX_NAVIGATION_FORM, WEBSIX_NAVIGATION_OTHER } websix_navigation_kind;
void websix_core_ask_navigation(websix_core *core, int enabled);
websix_navigation_kind websix_core_external_kind(websix_core *core);
/* the body of the form that address sends by POST, NULL for a GET. the caller frees it, without the files of an upload */
void *websix_core_external_post(websix_core *core, size_t *length);
/* window.close requested by a page, the interface dismisses and destroys the window */
int websix_core_close_requested(websix_core *core);
/* returns 0 with a text for an address that cannot be a page, an address the page core refuses later ends in the failed state */
int websix_core_load(websix_core *core, const char *url, char *error, size_t capacity);
/* the same as an app asks for it: header lines "Name: value" with \n between them, a method and a body. all of them may be null */
int websix_core_load_request(websix_core *core, const char *url, const char *method, const char *headers, const void *body, size_t length, char *error, size_t capacity);
int websix_core_back(websix_core *core);
int websix_core_forward(websix_core *core);
int websix_core_reload(websix_core *core);
/* the same page from what is stored, for one that may have its large scripts now */
int websix_core_load_again(websix_core *core);
/* the back and forward list for an interface that keeps its own, Safari does. seed fills the list of a new core with the addresses of a saved
   tab, http and https only, and loads nothing. go loads the entry that many places away, 0 loads the current one from the net. history copies
   the addresses, each ended by a zero byte, and returns how many there are; serial changes when the list or the place in it does */
void websix_core_seed_history(websix_core *core, const char *const *urls, int count, int current);
int websix_core_go(websix_core *core, int offset);
unsigned websix_core_history_serial(websix_core *core);
/* grows with every load that begins. a small page can begin and finish between two looks at the state: read this first and the state after it */
unsigned websix_core_navigations(websix_core *core);
int websix_core_history(websix_core *core, char *out, size_t capacity, int *current);
/* a load of the page itself that is no page is not kept as a file but left to the interface, for one that can show a PDF or knows an
   installer. take_handoff gives its address, 0 when there is none */
void websix_core_set_handoff(websix_core *core, int enabled);
int websix_core_take_handoff(websix_core *core, char *url, size_t capacity);
void websix_core_stop(websix_core *core);
/* size in points, the surface holds width * scale pixels, lowered if a side would pass 2048. a surface that
   cannot be allocated ends in the failed state with a message */
int websix_core_resize(websix_core *core, unsigned width, unsigned height, float scale);
/* what screen.width and screen.height say, in points, before the first page. never called: the size of the page */
void websix_set_screen_size(unsigned width, unsigned height);
/* tiled rendering uses the display pixel ratio for WebCore and can paint at a higher scale for visual zoom */
int websix_core_resize_display(websix_core *core, unsigned width, unsigned height, float device_scale, float raster_scale);
/* the height the page will have when the bars of the browser are out of the way. vh and the media queries count with it */
void websix_core_set_full_height(websix_core *core, unsigned height);
/* hands over the held tiles when they changed since the last call, 0 when not. pixels stay valid for two more
   calls. a tile sits at its document_y minus the scroll position asked for last, so the page follows the
   finger while the core still paints ahead */
int websix_core_tick(websix_core *core, websix_frame *frame);
/* takes a retained layer scene, image providers retain individual images before the caller releases the scene */
websix_scene *websix_core_take_scene(websix_core *core);
/* moves the wanted scroll position at once and returns the distance moved, smaller than delta_y at the ends
   of the page. the page follows at its next pass */
int websix_core_scroll(websix_core *core, int delta_y);
/* how far the page can scroll, both ends as websix_core_scroll_y counts */
void websix_core_scroll_range(websix_core *core, int *minimum, int *maximum);
/* a finger tap in view points: touchstart and touchend, followed by a click unless the page cancels the tap */
void websix_core_tap(websix_core *core, int x, int y);
/* the same with a finger that reaches this far: when nothing at the point takes a tap, the closest thing that does gets it */
void websix_core_tap_near(websix_core *core, int x, int y, int reach);
/* a finger in view points as page touch and pointer events: phase 0 begins, 1 moves, 2 ends, 3 cancels. no
   mouse events, so a drag selects nothing. carousels such as the YouTube Shorts feed move by them. phase 0
   belongs to the moment the finger comes down, websix_core_tap and websix_core_long_press_release end it too */
void websix_core_touch(websix_core *core, int phase, int x, int y);
/* 1 while the page called preventDefault on a touch event of the gesture in progress or its touch-action keeps the gesture, the interface then
   leaves scrolling to the page. the answer comes one core pass after the event, so the first points of a drag
   can have scrolled already */
int websix_core_touch_claimed(websix_core *core);
/* 1 when the touch in progress or the last one began on a button, where touch-action rules out the zoom of a double tap, or where the page
   called preventDefault: quick taps are that many taps. 0 until the core has seen the touch */
int websix_core_tap_at_once(websix_core *core);
/* two fingers at once: 0 is the one websix_core_touch began, 1 the one beside it. the phases are those of
   websix_core_touch, 4 is a finger that rests, -1 one that is not there */
void websix_core_two_touches(websix_core *core, int phase, int x, int y, int second_phase, int second_x, int second_y);
/* 1 while the page keeps a pinch, a map that zooms itself */
int websix_core_pinch_claimed(websix_core *core);
/* stops the core thread from running pages, for the time the app is in the background */
void websix_set_background(int background);
typedef enum {
    WEBSIX_INPUT_NONE,
    WEBSIX_INPUT_TEXT,
    WEBSIX_INPUT_MULTILINE,
    WEBSIX_INPUT_PASSWORD,
    WEBSIX_INPUT_EMAIL,
    WEBSIX_INPUT_URL,
    WEBSIX_INPUT_NUMBER,
    WEBSIX_INPUT_SEARCH
} websix_input_kind;
/* what the focused element accepts, WEBSIX_INPUT_NONE when no field or editable area has focus */
websix_input_kind websix_core_input_kind(websix_core *core);
/* typed text as utf-8, a line feed is the return key. returns 0 when nothing is focused for editing */
int websix_core_insert_text(websix_core *core, const char *text);
int websix_core_delete_backward(websix_core *core);
/* the text an input method is composing, utf-8 (the kana of Japanese before they are converted): the page shows it underlined in
   the field, `caret_start` and `caret_end` are utf-16 units inside it. an empty text ends the composition with nothing in the field.
   returns 0 when nothing is focused for editing */
int websix_core_set_composition(websix_core *core, const char *text, int caret_start, int caret_end);
/* ends the composition: `text` replaces what was composed, NULL keeps the composed text as it stands */
int websix_core_confirm_composition(websix_core *core, const char *text);
/* scrolls the caret into the visible part of the page, for after the keyboard has covered the bottom */
void websix_core_reveal_input(websix_core *core);
websix_load_state websix_core_state(websix_core *core);
/* the last main navigation became a download and left the old document on screen */
int websix_core_download_navigation(websix_core *core);
/* 1 when a download was queued, -1 when it was refused, 0 when none waits or the state has changed */
int websix_core_take_download_event(websix_core *core, websix_load_state shown_state);
const char *websix_core_status(websix_core *core);
int websix_core_scroll_y(websix_core *core);
/* the interface's requested offset, including movement not applied by WebCore yet */
int websix_core_scroll_offset(websix_core *core, uint64_t id, int *x, int *y);
/* one coherent copy for every layer in a display pass, a null core yields an empty state */
void websix_core_read_scroll_state(websix_core *core, websix_scroll_state *state);
/* the zoom of the page layout in percent, 100 until a pinch changes it. it belongs to the site: another site starts at 100 */
int websix_core_page_zoom(websix_core *core);
/* zooms the layout to percent (25 to 300, held to it) and keeps the page row at focal_y points from the view
   top under it, the page reflows to the new width. the zoom shows in websix_core_page_zoom once applied */
void websix_core_set_page_zoom(websix_core *core, int percent, int focal_y);
/* drops what the process can rebuild: resource and font caches, decoded images, the back list, a full script
   collection and the Skia caches */
void websix_core_release_memory(websix_core *core);
/* queues process-wide pressure cleanup without waiting for scripts, repeated pending requests are combined */
void websix_release_memory_async(void);
/* called about once a second while pages are on screen. the system ends the app at a fixed amount (1400 of 2009 MB on an iphone se) and says
   nothing before, so the garbage of the page before goes when a new one came, and that of a long lived page when it has grown. 1 when that
   is not enough: the interface should drop the pages nobody sees and call websix_release_memory_async */
int websix_watch_memory(void);
/* what the app holds now, 0 when the system does not say */
unsigned websix_memory_mb(void);
/* how the whole phone stands: 0 there is room, 1 the pages nobody sees should go, 2 the page on screen should give back what it can */
int websix_memory_tight(void);
/* what the whole phone still has, in MB. 0 when that is not known */
unsigned websix_memory_left_mb(void);
/* the app is about as large as ios lets it get on this phone, a little more and it is ended */
int websix_memory_at_end(void);
/* after pages were destroyed: their scripts and pictures go now and not with the next collection. the page on screen keeps what it shows */
void websix_sweep_memory_async(void);
/* writes the requests that are on their way or wait to stderr, for a page that does not get on */
void websix_log_network(void);
/* what the pages hold: scripts, documents with their addresses, caches, and the memory of the app by kind. for looking into a fault */
void websix_log_memory(void);
/* the address being loaded, or the committed document address */
const char *websix_core_url(websix_core *core);
const char *websix_core_title(websix_core *core);
int websix_core_can_go_back(websix_core *core);
int websix_core_can_go_forward(websix_core *core);
/* 0 to 1 while loading */
float websix_core_progress(websix_core *core);
int websix_core_is_secure(websix_core *core);
/* the next line the page wrote to its console, 0 when none. the core keeps the last 200, so a page that fails
   to run shows why: an error with its source and line */
int websix_core_take_console(websix_core *core, char *line, size_t capacity);
/* returns 1 once for each top-level document that finished loading */
int websix_core_take_visit(websix_core *core, websix_record *visit);

/* page translation. websix_core_run_script evaluates a script in an isolated world of the top frame (the page
   does not see what it keeps, it sees the document) and returns the result when it is a string, NULL when not
   or when it throws. it waits for the core thread, call it from a thread that may wait. free the answer with
   free */
const char *websix_translate_script(void);
char *websix_core_run_script(websix_core *core, const char *script);
/* the same among the scripts of the page itself, which share what it keeps. a number and a boolean come as text too, as UIWebView gives them.
   waits timeout_ms at most: a page that is busy for longer runs the script later and the answer is lost, 0 does not wait at all */
char *websix_core_evaluate(websix_core *core, const char *script, int timeout_ms);
/* a POST over https with the core roots (TLS 1.2 and newer on every ios, whatever the system offers). returns
   the status of the answer, or -1 and a failure text. free the answer with free. it blocks, call it from a
   thread of its own */
int websix_http_post(const char *url, const char *content_type, const char *body, size_t length, int timeout_seconds,
                     char **answer, size_t *answer_length, char *error, size_t error_capacity);

#define WEBSIX_SITE_HEADER_LIMIT 64
typedef struct {
    const char *origin;
    const char *name;
    const char *value;
    int enabled;
} websix_site_header;
/* replaces the rules together, an empty origin matches every https origin */
int websix_set_site_headers(const websix_site_header *rules, size_t count);
/* the user agent the pages are fetched with: the stream proxy of the interface sends it too, so a server sees one browser */
const char *websix_user_agent(void);
/* replaces the user agent of the port with the given text for every page, the stream proxy and the translator, NULL or an
   empty text brings the port's own back. the text loses the white space around it. returns 0 when it is taken, else
   a status of websix_useragent.h (empty after the trim, too long, a byte outside 0x20 to 0x7E) and nothing changes.
   a page in the desktop mode keeps its wide layout and sends this text too. the pages open now ask again when the
   interface reloads them. the pointer websix_user_agent returned stays valid, it is never freed */
int websix_set_user_agent(const char *text);

/* user scripts of the Tampermonkey format, see websix_userscript.h. the interface keeps a directory of .user.js files (the library) and tells the
   core where it is; the core runs the scripts of it that fit the address of each page. set_directory takes effect for the next page and reload
   must be called after the interface installed, removed, turned on or off a script. take_offer gives the address of a .user.js file that a page
   tried to open (the navigation is stopped), oldest first, 0 when there is none: the interface asks the person whether to install it */
void websix_userscripts_set_directory(const char *directory);
void websix_userscripts_reload(void);
int websix_userscripts_take_offer(char *url, size_t capacity);

/* reader mode and saving a page whole. both run in an isolated world of the top frame and return a malloc'd UTF-8 text (free it), NULL when there
   is no page, nothing to return, or no room. they block the calling thread until the core thread has run them: call them off the main thread.
   reader_page takes {"theme":"light"|"dark"|"black","accent":"#rrggbb","fontPercent":70..250} and returns the html of the article of the page
   (core/core/websix_reader.js over Readability), NULL when the page holds no article. page_snapshot returns the page as one html text with its
   pictures, style sheets and the fonts and backgrounds of those put inside from the memory cache of the core, as much as budget_bytes of them, the
   rest keeps its address on the net (core/core/websix_snapshot.js). scripts and frames are left out */
char *websix_core_reader_page(websix_core *core, const char *params);
char *websix_core_page_snapshot(websix_core *core, size_t budget_bytes);
/* loads html as the page at base_url (an http or https address, which the page, its history entry and its relative addresses take): the saved
   page or the reader page. the text is copied, only the first length bytes count. 0 when the address or the text is not usable */
int websix_core_load_html(websix_core *core, const char *html, size_t length, const char *base_url);

/* <video> and <audio> are WebCore elements, the core has no decoder and the system plays the stream. a media
   element that loads an http or https address makes the core queue an OPEN request with a new id, the
   interface opens a player for it, puts the video under the page where websix_core_videos says (the page
   paints a transparent hole there, so what it draws over the video stays over it) and reports with
   websix_core_media_event. ids are never reused */
typedef enum {
    WEBSIX_MEDIA_OPEN = 1,
    WEBSIX_MEDIA_PLAY,
    WEBSIX_MEDIA_PAUSE,
    WEBSIX_MEDIA_SEEK,
    WEBSIX_MEDIA_VOLUME,
    WEBSIX_MEDIA_RATE,
    /* the element let go of the stream, the id is not valid after it */
    WEBSIX_MEDIA_CLOSE,
    /* the page asked for the full screen player (value 1) or to leave it (value 0). a video plays on the page until it is asked for */
    WEBSIX_MEDIA_FULLSCREEN,
    /* media source only: the length of the page's video in seconds, 0 when it has none */
    WEBSIX_MEDIA_LENGTH
} websix_media_command;
typedef struct {
    websix_media_command command;
    unsigned id;
    /* OPEN only: the stream, the title of the page and 0 for audio */
    char url[4096];
    char title[256];
    int video;
    /* OPEN only: the Cookie header the page would send for the stream and the page origin as Referer, empty
       when none. the system player sends neither, so the interface hands them to the stream proxy. a header
       that does not fit is left out, never cut */
    char cookie[4096];
    char referer[512];
    /* SEEK: seconds. VOLUME: 0 to 1. RATE: times the normal speed, PLAY starts at the last one */
    double value;
    /* VOLUME: 1 when the element is muted */
    int muted;
    /* OPEN of a media source only: where the stream begins in the page's video, and the id it takes over from, 0 for none */
    double start;
    unsigned replaces;
} websix_media_request;
/* the next request of a page, 0 when there is none */
int websix_core_take_media(websix_core *core, websix_media_request *request);
/* the stream of a media source: an OPEN of an address starting with "websix-hls:" names its player id and
   this gives the stream (core/websix_hls.h) for it, with a reference the caller releases with
   websix_hls_release. null when there is none */
websix_hls *websix_core_mse_stream(websix_core *core, unsigned id);
typedef enum {
    /* the picture moves at the rate that was asked for */
    WEBSIX_MEDIA_PLAYING = 1,
    WEBSIX_MEDIA_PAUSED,
    WEBSIX_MEDIA_ENDED,
    /* value is the position in seconds */
    WEBSIX_MEDIA_TIME,
    /* value is the length in seconds, 0 when the stream has none (live) */
    WEBSIX_MEDIA_DURATION,
    /* value is 2 for a network failure, 3 when the stream cannot be decoded and 4 when it is not a stream the system plays */
    WEBSIX_MEDIA_ERROR,
    /* the size of the picture in pixels, value is the width and extra the height, 0 and 0 for sound only */
    WEBSIX_MEDIA_SIZE,
    /* value is 1 when enough is loaded to play on and 0 when playback ran dry and waits for data */
    WEBSIX_MEDIA_READY,
    /* the first picture can be shown */
    WEBSIX_MEDIA_FRAME,
    /* a seek finished, value is the position */
    WEBSIX_MEDIA_SEEKED,
    /* the loaded part around the position, value is its start and extra its end in seconds */
    WEBSIX_MEDIA_BUFFERED,
    /* the person left the full screen player, the element leaves its full screen state and the page hears fullscreenchange */
    WEBSIX_MEDIA_FULLSCREEN_LEFT,
    /* the person moved a media source video in the full screen player, value is the time in the page's video. the page loads
       that part and asks for the seek itself */
    WEBSIX_MEDIA_WANT_SEEK
} websix_media_event_kind;
/* what the player did, for the element that asked. an id the core does not know is ignored */
void websix_core_media_event(websix_core *core, unsigned id, websix_media_event_kind kind, double value, double extra);
/* where the page videos are as of the last layout, in view points of the view as it stands at that layout (the
   scroll position is not added: a fixed or sticky player keeps its place on screen while the page scrolls, and the
   interface fixes the place in the layer that holds the video when the scene of the same layout arrives). a
   hidden video or one without a player is not listed. layer is the scene layer id that holds the video, 0 when unknown: the system player picture goes into that layer over its tiles and under what lies
   over it, so a black background painted under the video does not hide it. without a layer it lies under the
   whole page and shows only through what is clear */
#define WEBSIX_MAX_VIDEOS 8
typedef struct {
    unsigned id;
    int x, y, width, height;
    uint64_t layer;
} websix_video;
int websix_core_videos(websix_core *core, websix_video *out, int capacity);

/* subresource requests to listed analytics, pixel and ad hosts fail before a connection opens. shared by
   every core, on by default. a page opened by address is never blocked */
void websix_set_tracker_blocking(int enabled);
int websix_tracker_blocking(void);
/* requests stopped since the process started */
unsigned long long websix_blocked_requests(void);
/* requests stopped on the page this core shows, counted from the start of its last load */
unsigned websix_core_blocked_on_page(websix_core *core);

/* scripts over the limits of the phone (websix_script_limits_for) are not loaded and a script that runs too long is ended. enabled lets
   all of them run, a site can be allowed by itself. a change counts for what loads next */
void websix_set_large_scripts(int enabled);
void websix_large_scripts_set_site(const char *host, int allow);
int websix_large_scripts_site(const char *host);
/* the same without a decision of the person, it lasts as long as the process. NULL takes all of them back */
void websix_large_scripts_pass_site(const char *host);
/* scripts left out on the page this core shows, counted from the start of its last load */
unsigned websix_core_skipped_scripts(websix_core *core);
/* the page has loaded, large scripts were left out and nothing is on it. 2 when somebody has tapped on it since */
int websix_core_empty_page(websix_core *core);

/* the user's rules for the blocker in adblock plus syntax (websix_filter.h), on top of the shipped ones, each
   call replaces the set before. the report counts lines taken, skipped, unsupported and refused, it may be
   NULL */
typedef struct {
    size_t added;
    size_t skipped;
    size_t unsupported;
    size_t invalid;
    size_t dropped;
} websix_adblock_report;
void websix_adblock_set_rules(const char *text, size_t length, websix_adblock_report *report);
/* nothing is blocked or hidden on pages of a host and its subdomains while it is paused. nothing happens in the private session */
void websix_adblock_set_site_paused(const char *host, int paused);
int websix_adblock_site_paused(const char *host);

/* the directory for what sites keep: cookies.db and local-storage.txt. call it before the first core is
   created, without it cookies and local storage live in memory. returns 0 with a text when it cannot be
   written */
int websix_set_site_data(const char *directory, char *error, size_t capacity);
/* writes local storage now, the app calls it when it goes to the background */
void websix_flush_site_data(void);
/* forgets every cookie and all local storage, logins included */
void websix_clear_site_data(void);
/* every connection goes over this interface ("en0"), NULL leaves the way to the system */
void websix_set_interface(const char *name);
/* how the phone is held: 0, 90 (home button right), -90 or 180. pages find it as window.orientation and get orientationchange.
   call it after the new size */
void websix_core_set_orientation(websix_core *core, int degrees);
/* pages find navigator.standalone true, as on the home screen */
void websix_set_standalone(int enabled);
/* cookies an app shares with its pages. expires counts seconds since 1970, 0 lasts as long as the process */
typedef struct {
    const char *name, *value, *domain, *path;
    double expires;
    int secure, http_only;
} websix_cookie;
/* returns at once, a load asked for afterwards has them */
void websix_cookies_put(const websix_cookie *list, int count);
/* hears on the core thread what a site set. the texts live as long as the call */
void websix_cookies_set_observer(void (*observer)(const websix_cookie *list, int count));

/* the Cookie header the current session (the profile's, or the private one while it is on) would send to the
   address: name=value pairs, HttpOnly and Secure ones included. returns its length, 0 when none match or the
   address is not valid, -1 when it does not fit capacity (out is empty then). waits for the core thread, call it
   from a thread that may wait */
int websix_cookie_header(const char *url, char *out, size_t capacity);

/* the private session: pages that start keep cookies, local storage and databases in memory and use no stored
   responses or bytecode, pages started before keep what they had. turn it on before the first private page
   exists and off once the profile's pages run again, no profile page may load while it is on. history is the
   interface's to drop. shared by every core, off at start */
void websix_set_private_session(int enabled);
int websix_private_session(void);
/* forgets the cookies, local storage and databases the private session made, called when the last private tab
   has gone */
void websix_clear_private_session(void);

/* keeps responses of plain GET requests in this directory, which must exist, belong to the user and have mode
   0700. a response with a freshness lifetime is served from disk until it expires, one with a validator is
   asked about first, back and forward use any stored copy. one cache per process, call it once before the
   first load. returns 0 and fills the error text when the directory is unusable */
int websix_set_http_cache(const char *directory, size_t max_bytes, char *error, size_t capacity);
/* removes every stored response */
void websix_clear_http_cache(void);
/* waits until responses queued for storing are on disk, for the moment the app leaves the foreground */
void websix_flush_http_cache(void);

/* keeps the bytecode of external scripts in this directory (it must exist, belong to the user and have mode
   0700). a script loaded again, in this run or the next, skips the parser and bytecode generator. one cache
   per process, call it once before the first core. returns 0 and fills the error text when the directory is
   unusable */
int websix_set_bytecode_cache(const char *directory, size_t max_bytes, char *error, size_t capacity);
/* removes every stored script */
void websix_clear_bytecode_cache(void);
/* writes the bytecode that pages gathered so far, for the moment the app leaves the foreground */
void websix_flush_bytecode_cache(void);
/* files mapped for a script, files that did not match the script and were replaced, files written and bytes written */
void websix_bytecode_cache_statistics(unsigned long long *loaded, unsigned long long *stale, unsigned long long *stored, unsigned long long *bytes);

/* files pages hand over instead of showing them. a download keeps going while the tab changes, the list is
   the same for every tab */
/* a paused download keeps its part file and counts as unfinished: it stays on the list until it is resumed or cancelled */
enum { WEBSIX_DOWNLOAD_QUEUED, WEBSIX_DOWNLOAD_RUNNING, WEBSIX_DOWNLOAD_DONE, WEBSIX_DOWNLOAD_FAILED, WEBSIX_DOWNLOAD_CANCELLED, WEBSIX_DOWNLOAD_PAUSED };
typedef struct {
    unsigned id;
    int state;
    /* bytes written, and bytes expected, 0 when the server did not say */
    long long received;
    long long total;
    /* the file name, the address while it is not known yet */
    char name[256];
    char path[1024];
    char error[159];
    /* asked for in the sheet of a picture, not by a link */
    unsigned char from_hit;
} websix_download;
/* the folder the files go to, set before the first page. it is made when the first file comes */
void websix_downloads_set_directory(const char *path);
/* the downloads of this run, newest first. any thread */
int websix_downloads_list(websix_download *out, int capacity);
void websix_download_cancel(unsigned id);
/* stops a queued or running download and keeps what came. resuming sends a Range request that must match the
   first answer (same validator, a 206 that starts where the file ends), a server that cannot do it makes the
   download start over. other states are left alone. downloads end with the app, a part file of an earlier run
   is not picked up */
/* the app is hidden (after websix_set_background(1)) and downloads go on: the thread runs again to serve
   transfers, pages are hidden and make no passes or frames. 0 holds it still again, when the last download
   ended or the time the system gives a hidden app is over. websix_set_background(0) ends the quiet run. the
   system ends a hidden app that runs too long, so the interface pauses downloads before that */
void websix_set_background_downloads(int enabled);
/* called on the core thread when a download ended (done, failed or cancelled) or was paused, with the id the
   list shows. it must return quickly and only hand the event to another thread */
typedef void (*websix_download_observer)(unsigned id, int state, void *context);
void websix_downloads_set_observer(websix_download_observer observer, void *context);
void websix_download_pause(unsigned id);
void websix_download_resume(unsigned id);
/* takes a finished, failed or cancelled entry off the list, the file stays */
void websix_download_forget(unsigned id);

/* a site asked for a name and a password. the interface shows the question and answers with both strings, or
   a null user to refuse, and then the page shows what the server sent */
typedef struct {
    unsigned id;
    char host[256];
    int port;
    char realm[256];
    /* "Basic" or "Digest" */
    char scheme[16];
    int secure;
    /* how many times the server refused the credentials of this question */
    int failures;
} websix_auth_request;
int websix_core_take_auth(websix_core *core, websix_auth_request *out);
void websix_core_auth_respond(websix_core *core, unsigned id, const char *user, const char *password);

/* alert, confirm and prompt of a script. the core thread waits for the answer, so every page stands still until it comes.
   without websix_dialogs_enable nobody is asked and the script gets a no */
enum { WEBSIX_DIALOG_ALERT, WEBSIX_DIALOG_CONFIRM, WEBSIX_DIALOG_PROMPT };
typedef struct {
    unsigned id;
    int kind;
    char host[256];
    char message[4096];
    char value[1024];
} websix_dialog;
void websix_dialogs_enable(int enabled);
int websix_core_take_dialog(websix_core *core, websix_dialog *out);
/* text is what was typed for a prompt */
void websix_core_answer_dialog(websix_core *core, unsigned id, int accepted, const char *text);
/* says no to whatever the page asks, also when it was not taken yet */
void websix_core_drop_dialog(websix_core *core);

/* geolocation. a page that asks for the position puts a question here (its origin address), the interface
   answers with websix_core_geolocation_answer and, while websix_core_geolocation_wanted says 1, runs the
   location manager and passes fixes with websix_core_geolocation_position. a value the system does not know
   is NaN, a denial or failure goes through websix_core_geolocation_error */
typedef struct {
    unsigned id;
    char origin[256];
} websix_geolocation_request;
int websix_core_take_geolocation_request(websix_core *core, websix_geolocation_request *out);
void websix_core_geolocation_answer(websix_core *core, unsigned id, int allow);
/* 1 while a page watches the position, high_accuracy then tells whether it wants the best the device has */
int websix_core_geolocation_wanted(websix_core *core, int *high_accuracy);
void websix_core_geolocation_position(websix_core *core, double latitude, double longitude, double accuracy, double altitude, double altitude_accuracy,
    double heading, double speed, double timestamp);
/* denied is 1 when the person or the system refused the position, 0 when it cannot be had now */
void websix_core_geolocation_error(websix_core *core, int denied, const char *message);

/* notifications. a page that asks for the permission puts a question here (its origin address), the interface
   answers with websix_core_notification_answer and the core remembers the decision. a shown notification goes
   into a second queue taken with websix_core_take_notification: a banner while the app is shown, a local
   notification while hidden */
typedef struct {
    unsigned id;
    char origin[256];
} websix_notification_request;
int websix_core_take_notification_request(websix_core *core, websix_notification_request *out);
void websix_core_notification_answer(websix_core *core, unsigned id, int allow);
typedef struct {
    char origin[256];
    char title[256];
    char body[512];
    char tag[128];
} websix_notification;
int websix_core_take_notification(websix_core *core, websix_notification *out);

/* what the person decided for sites, kept in files of the site data directory (websix_set_site_data):
   geolocation and notifications per origin such as "https://example.com", and the blocker pause per host. the
   interface lists and takes back decisions, a site without one asks again. nothing is added in the private
   session */
typedef enum {
    WEBSIX_SITE_GEOLOCATION = 0,
    WEBSIX_SITE_NOTIFICATIONS = 1,
    /* the sites where the ad blocker is paused: "allowed" of an entry is 1 */
    WEBSIX_SITE_ADBLOCK_PAUSED = 2,
    /* the sites whose large scripts run */
    WEBSIX_SITE_LARGE_SCRIPTS = 3
} websix_site_kind;
size_t websix_site_count(websix_site_kind kind);
/* the index-th site, newest decision first: its key into key of capacity bytes and whether it is allowed. 0
   when there is no such site */
int websix_site_entry(websix_site_kind kind, size_t index, char *key, size_t capacity, int *allowed);
void websix_site_remove(websix_site_kind kind, const char *key);
void websix_site_clear(websix_site_kind kind);

/* the text the user selected. places are in document points with the scroll position they were taken at, the
   interface puts them on screen by their difference to the position of the moment */
typedef struct {
    int active;
    int start_x, start_y, start_height;
    int end_x, end_y, end_height;
    int scroll_y;
    /* the selected text as utf-8, cut at the end of the buffer */
    char text[2048];
} websix_selection;
/* selects the word at a point of the view */
void websix_core_select_word(websix_core *core, int x, int y);
/* selects from one point to another, both at their words. the interface moves the end that the user drags and keeps the other */
void websix_core_select_range(websix_core *core, int from_x, int from_y, int to_x, int to_y);
void websix_core_select_all(websix_core *core);
void websix_core_select_clear(websix_core *core);
/* the selection as of the last pass of the core thread, 0 when nothing is selected */
int websix_core_selection(websix_core *core, websix_selection *out);
/* all of its text, for free(). NULL when nothing is selected */
char *websix_core_selection_text(websix_core *core);

/* what lies under a finger that stays down. a link, an image or a video is reported instead of a selection, other text
   is selected as before. places are in view points. addresses are absolute http or https: an inline data
   image or a javascript link is no target, an address that does not fit is dropped, so a link around a huge
   image still shows its own address */
#define WEBSIX_HIT_URL 2048
typedef struct {
    int x, y;
    char link[WEBSIX_HIT_URL];
    /* the text the link shows, cut at the end of the buffer, empty when the link holds a picture */
    char link_text[256];
    char image[WEBSIX_HIT_URL];
    /* the source of the audio or video element under the finger, empty when there is none. a stream the page
       builds in memory (a blob address) is no target */
    char media[WEBSIX_HIT_URL];
} websix_hit;
void websix_core_long_press(websix_core *core, int x, int y);
/* the finger of a long press lifts at x, y (where the press began). a press that selected nothing and opened
   no sheet was a slow tap on a control, which Safari clicks on lift, and the click is sent here. a press that
   selected text or opened a sheet sends nothing */
void websix_core_long_press_release(websix_core *core, int x, int y);
/* the answers to long presses that found a link or an image, oldest first, 0 when there is none */
int websix_core_take_hit(websix_core *core, websix_hit *out);
/* queues the file at an address a hit reported as a download, with the address of the page as the referrer and
   its cookies. the list of downloads shows it, and the core says in a message when the address cannot be
   downloaded. http and https only */
void websix_core_download(websix_core *core, const char *url);

/* the page as a desktop browser sees it: the user agent of Safari on a Mac and a layout at least 980 points
   wide where the zoom floor allows (50 percent shows 640 points on a phone), applied to each new site until
   turned off. the interface reloads, the page does not change by itself. a core starts in the mobile mode */
void websix_core_set_desktop(websix_core *core, int enabled);
int websix_core_desktop(websix_core *core);

/* find in page: every match is marked, the current one is selected and scrolled into view. direction 0 starts
   at the top, 1 goes to the next match and -1 to the previous, both wrap. matches are counted up to
   WEBSIX_FIND_MAX, case is ignored, an empty text clears the search */
#define WEBSIX_FIND_MAX 500
typedef struct {
    /* 1 while a search is shown on the page */
    int active;
    /* matches found, 0 when there is none, and the place of the current one from 1 */
    int count;
    int index;
} websix_find_state;
void websix_core_find(websix_core *core, const char *text, int direction);
/* removes the marks and the selection of the search */
void websix_core_find_clear(websix_core *core);
/* the result of the last search as of the last pass of the core thread */
void websix_core_find_state(websix_core *core, websix_find_state *out);
/* the search of an interface that shows one match at a time, as safari does. the first call only counts and
   leaves the page as it is, the second one marks the match and scrolls it into view: direction 0 or a new text
   starts at the first, 1 and -1 go on from the current one. the page's own selection stays. both end with
   websix_core_find_clear, and the state is that of the last call once nothing is pending */
void websix_core_find_count(websix_core *core, const char *text);
void websix_core_find_step(websix_core *core, const char *text, int direction);
int websix_core_find_pending(websix_core *core);

/* controls the page asks the person to operate. the interface shows the question and answers by id, an
   unanswered question stays open and a new page or a closed popup makes an answer to an old id harmless */

/* a drop-down list (select): the items as the page lists them, group labels and separators included, the
   select's place in view points and the item chosen now. an answer of -1, or the id of a list that closed,
   changes nothing */
#define WEBSIX_CHOICE_MAX 256
#define WEBSIX_CHOICE_TEXT 128
enum { WEBSIX_CHOICE_DISABLED = 1, WEBSIX_CHOICE_GROUP = 2, WEBSIX_CHOICE_SEPARATOR = 4, WEBSIX_CHOICE_SELECTED = 8 };
typedef struct {
    char text[WEBSIX_CHOICE_TEXT];
    int flags;
} websix_choice_item;
typedef struct {
    unsigned id;
    /* items listed (at most WEBSIX_CHOICE_MAX, a longer list is cut) and the one chosen, -1 for none */
    int count;
    int selected;
    /* 1 for a select with multiple, which the page draws as a list in its own layout: chosen items carry
       WEBSIX_CHOICE_SELECTED and the answer is websix_core_choices_respond with every item that stays chosen.
       the core takes a tap on such a list and the page sees it only through that answer */
    int multiple;
    int x, y, width, height;
    websix_choice_item items[WEBSIX_CHOICE_MAX];
} websix_choice;
int websix_core_take_choice(websix_core *core, websix_choice *out);
void websix_core_choice_respond(websix_core *core, unsigned id, int index);
/* the answer for a multiple list: the indexes of the chosen items (a count of -1 changes nothing). the select
   options take that state and the page hears one input and one change event when it differs from before */
void websix_core_choices_respond(websix_core *core, unsigned id, const int *indexes, int count);

/* a file field: what it accepts as written in accept (types and extensions, comma separated) and whether more
   than one file is allowed. the answer lists paths of readable files, none when cancelled. the page reads
   them in place, so they stay until the page is closed */
typedef struct {
    unsigned id;
    int multiple;
    char accept[512];
} websix_file_request;
int websix_core_take_files(websix_core *core, websix_file_request *out);
void websix_core_files_respond(websix_core *core, unsigned id, const char *const *paths, int count);

/* a date and time field: its type ("date", "time", "datetime-local", "month" or "week"), the value in that
   type's format ("2026-11-15", "13:45", "2026-11-15T13:45", "2026-11", "2026-W46", empty for none) and the
   limits as the page counts them (ms since 1970 for date, datetime-local and week, ms since midnight for
   time, months since 1970 for month) */
typedef struct {
    unsigned id;
    char type[24];
    char value[64];
    double minimum, maximum, step;
    int x, y, width, height;
} websix_date_request;
int websix_core_take_date(websix_core *core, websix_date_request *out);
/* a value in the format of the type sets the field, null leaves it as it was */
void websix_core_date_respond(websix_core *core, unsigned id, const char *value);

/* a color field: the color as "#rrggbb" (transparency is cut to the opaque part, the field has no alpha) and
   where it is. the answer is "#rrggbb" or "#RRGGBB" in either case, null leaves the field as it was */
typedef struct {
    unsigned id;
    char value[16];
    int x, y, width, height;
} websix_color_request;
int websix_core_take_color(websix_core *core, websix_color_request *out);
void websix_core_color_respond(websix_core *core, unsigned id, const char *value);

/* blocks of the page that scroll on their own, such as overflow auto panels and text areas. the core
   publishes them after every layout, the interface asks which lies under the finger and sends the movement
   there before the rest goes to the page */
int websix_core_scroll_inner(websix_core *core, int x, int y, int dx, int dy, int *rest_dx, int *rest_dy);

/* a finger let go at x, y: where what it moved has to come to rest because the page asks for it (css scroll
   snap). glide is how far it would go on by itself and velocity its speed along the axis, both may be 0.
   returns the id for websix_core_scroll_offset and the offset there, 0 when it may stop anywhere */
uint64_t websix_core_snap_target(websix_core *core, int x, int y, int vertical, float glide, float velocity, int *target);

/* time spent in each phase of websix_core_tick since creation, for finding slow pages */
typedef struct {
    long long events_ms;
    long long rendering_ms;
    long long layout_ms;
    long long paint_ms;
    /* worker batches that rasterized content, geometry-only scene publications do not repaint tiles */
    long long paints;
    long long rendering_updates;
    /* layouts of the current document */
    long long layouts;
    /* tiles painted whole and tiles that only had a changed part painted again */
    long long tiles_full;
    long long tiles_partial;
    /* core thread passes, passes that came more than 100 ms after the one before, and the longest wait
       between two. a long wait is a script or layout that kept the thread and the picture stays as it was
       meanwhile */
    long long ticks;
    long long slow_ticks;
    long long longest_tick_gap_ms;
} websix_core_stats;
void websix_core_read_stats(websix_core *core, websix_core_stats *stats);

/* milliseconds since the core thread finished a pass, a page that does not answer keeps it, 0 in the background. any thread */
long long websix_core_stalled_ms(void);
/* ends the script that keeps the core thread, the page goes on and its next script runs. returns 0 when none runs. any thread */
int websix_stop_scripts(void);

#ifdef __cplusplus
}
#endif
#endif
