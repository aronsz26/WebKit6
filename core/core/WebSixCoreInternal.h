#pragma once

#include "websix_core.h"
#include "websix_navigation.h"
#include "IntRect.h"
#include "DOMWrapperWorld.h"
#include "Page.h"
#include "FrameLoaderTypes.h"
#include "VisibleSelection.h"
#include "GeolocationClient.h"
#include "NotificationClient.h"
#include "UserContentProvider.h"
#include "GraphicsLayer.h"
#include "ScrollSnapOffsetsInfo.h"
#include "WebSixRaster.h"
#include <atomic>
#include <pthread.h>
#include <deque>
#include <functional>
#include <optional>
#include <unordered_map>
#include <string>
#include <vector>
#include <wtf/MonotonicTime.h>
#include <wtf/CompletionHandler.h>
#include <wtf/RefPtr.h>
#include <wtf/text/CString.h>
#include <wtf/text/WTFString.h>
#include <memory>

namespace JSC {
class VM;
}

// everything below the core thread comment is touched on that thread only, the shared block is guarded by the lock
class WebSixBackForwardClient;

struct websix_core {
    websix_core() { pthread_mutex_init(&lock, nullptr); }
    ~websix_core() { pthread_mutex_destroy(&lock); }
    // answers that page controls wait for, by question id. declared before the page so they outlive it, a
    // list the page destroys hides itself and looks here
    unsigned next_control_id { 1 };
    std::unordered_map<unsigned, std::function<void(int)>> choice_waiting;
    std::unordered_map<unsigned, std::function<void(std::vector<int>&&, bool)>> multi_waiting;
    std::unordered_map<unsigned, std::function<void(const char*)>> color_waiting;
    std::unordered_map<unsigned, std::function<void(std::vector<std::string>&&)>> file_waiting;
    std::unordered_map<unsigned, std::function<void(const char*)>> date_waiting;
    // the sheet that hides ad slots of the site, as last given to the page's content provider. core thread
    // only
    WTF::String hiding_css;
    // requests the ad blocker stopped since the main frame began to load, read by the interface
    std::atomic<unsigned> blocked_on_page { 0 };
    // what the scripts of the page have in bytes so far, and those that were left out. see WebSixScriptLimits.cpp
    size_t script_bytes { 0 };
    size_t own_script_bytes { 0 };
    // a small player of ours stands in for a large one (WebSixScriptLimits::standIn), and what the small scripts in the page took beyond the limits since
    bool has_stand_in { false };
    size_t stand_in_bytes { 0 };
    // what the core thread had worked when the page came
    double cpu_at_commit { 0 };
    long long input_at_commit { 0 };
    // what webassembly has worked for it, see wasmIsOver
    double wasm_seconds { 0 };
    // the addresses of scripts that were left out, a page that asks again gets its answer without the network
    HashSet<String> refused_scripts;
    // how often each large script ran in the frames of the page
    HashMap<String, unsigned> large_runs;
    // the height with the bars of the browser put away, 0 when nobody said
    unsigned full_height { 0 };
    bool filling_pictures { false };
    // 1 when it stays empty, 2 when a person has tapped on it since
    std::atomic<int> empty_page { 0 };
    std::atomic<long long> empty_input_ms { 0 };
    // the page threw itself away over an error of its own, it is shown without its scripts: this document, and the one that comes next
    bool bare { false };
    bool bare_next { false };
    // the page came with its content from the server, not only with a script that makes it
    bool had_content { false };
    bool is_private { false };
    bool unseen { false };
    // while the page loads on a slow phone no pass draws before this. a touch or a scroll clears it
    MonotonicTime next_loading_pass;
    // calm_timers: when the page changed last, when it was touched last and the processor time of the thread at the last look
    bool timers_calm { false };
    long long last_change_ms { 0 };
    std::atomic<long long> last_input_ms { 0 };
    long long usage_since_ms { 0 };
    long long usage_ms { 0 };
    std::atomic<unsigned> skipped_scripts { 0 };
    RefPtr<WebCore::Page> page;
    // answers to the page for the position of the device, see WebSixGeolocation.cpp. the page lets go of it when it is destroyed
    RefPtr<WebCore::GeolocationClient> geolocation_client;
    std::shared_ptr<WebCore::NotificationClient> notification_client;
    // the world the translation library runs in, made on its first use; destroyed before the page
    RefPtr<WebCore::DOMWrapperWorld> translate_world;
    unsigned popup_depth { 0 };
    // the navigation to an address of another site that waits until the interface says whether an app opened it as a
    // universal link. core thread only; resolved at the next decision, a stop, a new load and the destroy
    WTF::CompletionHandler<void(WebCore::PolicyAction)> external_decision;
    // every new address of the main frame waits for the interface, see websix_core_ask_navigation
    std::atomic<bool> ask_navigation { false };
    // core thread only: a step in the history or a reload was asked for by the interface itself
    bool quiet_navigation { false };
    // a link that asked for a window of its own is opened here, the load that follows is still the link
    bool window_link { false };
    // the page is shown as a desktop browser would: the user agent and the layout width follow it for each new site
    bool desktop { false };
    // the search the find bar runs: its text and the place of the current match, counted by the core
    WTF::String find_text;
    int find_index { 0 };
    int find_count { 0 };
    std::unique_ptr<WebSix::Raster> raster;
    RefPtr<WebCore::GraphicsLayer> graphics_root;
    std::shared_ptr<const WebSix::Scene> recorded_scene;
    uint64_t scene_generation { 0 };
    uint64_t applied_scroll_revision { 0 };
    // the loads that wait for a name and a password, by the number the question carries
    std::unordered_map<unsigned, std::function<void(std::optional<std::pair<WTF::String, WTF::String>>)>> auth_waiting;
    unsigned next_auth_id { 1 };
    // a document was shown at least once, so a load that ends in a download leaves a page on the screen
    bool document_shown { false };
    // the main load was handed to a download, the interruption that WebCore reports for it is no failure
    bool download_handoff { false };
    bool download_navigation { false };
    std::deque<int> download_events;
    // the selection whose text the shared copy holds, the text of a large one is read again only when it changes
    std::optional<WebCore::VisibleSelection> published_selection;
    // the zoom of the page layout in percent, set by a pinch, and the site it was set for
    int page_zoom_percent { 100 };
    // the zoom the open document's viewport tag set, 100 while it set none: a document without a tag takes
    // back only a zoom the previous tag made
    int viewport_zoom_percent { 100 };
    // the page has no viewport tag
    bool viewport_free { false };
    float fitted_width { 0 };
    WTF::String zoom_host;
    websix_navigation* navigation { nullptr };
    // the entries of that list that the open document made itself, owned by the page
    WebSixBackForwardClient* own_history { nullptr };
    uint64_t token { 0 };
    // the core already began the navigation for the load that is about to start
    bool begun { false };
    // the page went on to this load by itself
    bool led_on { false };
    bool committed { false };
    WTF::CString url;
    WTF::CString title;
    char status[256] { };
    websix_load_state state { WEBSIX_LOAD_IDLE };
    websix_page_error page_error { WEBSIX_PAGE_ERROR_OTHER };
    CString refused;
    float progress { 0 };
    bool secure { false };
    bool can_go_back { false };
    bool can_go_forward { false };
    // counts the changes of the list, the interface compares it with the one it copied last
    unsigned history_serial { 0 };
    // loads that began, also those that were over before anybody looked
    unsigned navigations { 0 };
    unsigned published_history { 0 };
    bool handoff { false };
    bool visit_ready { false };
    websix_record visit { };
    float scale { 1 };
    unsigned width { 0 };
    unsigned height { 0 };
    // the next frame must repaint the whole view
    websix_core_stats stats { };
    bool dirty { true };
    bool rendering { true };
    // the last long press found a link or an image, the drag that follows it must not grow a selection
    bool press_on_target { false };
    // the last long press selected nothing and opened no sheet (the finger was on a button, a checkbox or a
    // frame), so the release has to click it
    bool press_passes_through { false };
    // the page has a finger that came down and did not leave yet. its touchstart was cancelled by the page, it is held long enough for a
    // press, and the way it may scroll the page by touch-action
    bool touch_open { false };
    bool touch_start_prevented { false };
    bool touch_held { false };
    bool touch_decided { false };
    bool touch_scrolls_x { true };
    bool touch_scrolls_y { true };
    bool touch_zooms { true };
    // a second finger beside it
    bool second_open { false };
    WebCore::IntPoint second_last { };
    WebCore::IntPoint touch_from { };
    WebCore::IntPoint touch_last { };
    // a media element got or lost its stream, or showed its first picture: the video places are published again at the next pass
    bool media_dirty { false };
    bool suspended { false };
    std::atomic<int> parked { 0 };
    unsigned dialogs { 0 };
    // nobody is left who could answer a question
    std::atomic<bool> closing { false };
    MonotonicTime dialogs_since;

    pthread_mutex_t lock;
    struct Shared {
        // ownership passes to the interface when it takes this window
        websix_core* popup { nullptr };
        bool close_requested { false };
        // a link for another app, until the interface takes it
        bool external_pending { false };
        bool external_universal { false };
        websix_navigation_kind external_kind { WEBSIX_NAVIGATION_OTHER };
        std::string external_url;
        // with websix_core_ask_navigation: addresses with a scheme of an app, pages speak to the app they are in by them, often several at once
        std::deque<std::pair<std::string, websix_navigation_kind>> external_calls;
        bool external_post { false };
        std::vector<uint8_t> external_body;
        std::string oauth_state;
        websix_load_state state { WEBSIX_LOAD_IDLE };
        bool download_navigation { false };
        std::deque<int> download_events;
        websix_page_error page_error { WEBSIX_PAGE_ERROR_OTHER };
        std::string refused;
        float progress { 0 };
        bool secure { false };
        bool can_go_back { false };
        bool can_go_forward { false };
        unsigned navigations { 0 };
        unsigned history_serial { 0 };
        int history_current { 0 };
        std::vector<std::string> history;
        std::string handoff_url;
        std::string url;
        std::string title;
        std::string status;
        websix_input_kind input_kind { WEBSIX_INPUT_NONE };
        websix_core_stats stats { };
        std::deque<websix_record> visits;
        // what media elements asked of the player, bounded so a script that calls play() in a loop cannot grow it
        std::deque<websix_media_request> media;
        // the places of the videos as of the last layout
        std::vector<websix_video> videos;
        // what the page wrote to its console and what failed while it loaded, newest last
        std::deque<std::string> console;
        // the scroll position the interface asked for last, which the core thread applies at its next pass
        int scroll_y { 0 };
        int scroll_min { 0 };
        int scroll_max { 0 };
        int page_zoom { 100 };
        bool scroll_pending { false };
        // the page called preventDefault on a touch event of the gesture in progress: the interface must not scroll under the finger
        bool touch_claimed { false };
        bool pinch_claimed { false };
        // every tap here counts at once, a second one does not zoom
        bool tap_at_once { false };
        uint64_t scroll_revision { 0 };
        // questions for the user that the interface has not taken yet
        std::deque<websix_auth_request> auth_requests;
        // links and images that a long press found, bounded so a page cannot make the interface fall behind by itself
        std::deque<std::unique_ptr<websix_hit>> hits;
        // the controls of the page that wait for the person: lists are large, so they are kept by pointer
        std::deque<std::unique_ptr<websix_choice>> choices;
        std::deque<websix_file_request> files;
        std::deque<websix_date_request> dates;
        std::deque<websix_color_request> colors;
        // questions of pages about the position of the device, and whether a page watches it now
        std::deque<websix_geolocation_request> geolocation_requests;
        // questions of pages about showing notifications, and the notifications they showed that the interface has not taken yet
        std::deque<websix_notification_request> notification_requests;
        std::deque<websix_notification> notifications;
        // the streams that media sources made for the interface, by the id of the player that plays each one, each held once for this table
        std::unordered_map<unsigned, websix_hls*> mse_streams;
        bool geolocation_wanted { false };
        bool geolocation_accuracy { false };
        bool desktop { false };
        websix_find_state find { };
        // searches asked for and not done yet
        int finds_pending { 0 };
        // what the user has selected as of the last pass
        websix_selection selection { };
        WTF::CString selection_text;
        // blocks that scroll on their own as of the last layout, in document points. the movement the
        // interface sent and the core thread has not applied is kept per block so a gesture sees how much
        // room is left
        struct Scroller {
            uint64_t id { 0 };
            int x { 0 }, y { 0 }, width { 0 }, height { 0 };
            int left { 0 }, top { 0 }, max_left { 0 }, max_top { 0 };
            int pending_x { 0 }, pending_y { 0 };
            bool scrolls_x { false }, scrolls_y { false };
            // the places it comes to rest at, null for the most part
            std::shared_ptr<const WebCore::LayoutScrollSnapOffsetsInfo> snap;
        };
        std::shared_ptr<const WebCore::LayoutScrollSnapOffsetsInfo> page_snap;
        std::vector<Scroller> scrollers;
        int scrollers_scroll_x { 0 };
        int scrollers_scroll_y { 0 };
        struct InnerScroll {
            uint64_t id;
            int dx, dy;
        };
        std::deque<InnerScroll> inner_scrolls;
        // loads the interface asked for and loads the core thread has started, while they differ the state stays loading
        unsigned loads_requested { 0 };
        unsigned loads_started { 0 };

    } shared;
    // the interface thread's copies behind the string getters
    std::string ui_url;
    std::string ui_refused;
    std::string ui_title;
    std::string ui_status;
};

namespace WebCore {
class Element;
class LocalFrameView;
class NavigationAction;
class ResourceRequest;
}

void websix_core_console(websix_core&, const std::string&);
// core thread: waits until the person answered a dialog of the page
bool core_ask(websix_core&, WebCore::LocalFrame&, int kind, const WTF::String& message, const WTF::String& value, WTF::String& result);
// core thread only: the core has not been destroyed
bool websix_core_is_live(websix_core*);
void websix_for_each_core(const std::function<void(websix_core&)>&);
// the roots the translation requests are verified with, the same file the page loads use
void websix_translate_set_roots(const char*);
// core thread only: gives media elements the player of the interface, once for the process
void websix_media_install();
// core thread only: finds where the videos of the page are after a layout
void websix_media_publish(websix_core&, WebCore::LocalFrameView&);
// core thread only: ends the media ids of a core that is being destroyed
void websix_media_forget(websix_core&);
void websix_wasm_forget(JSC::VM&);
// core thread only: the element is a video with a player of the interface, or holds one, so the full screen player can take it
bool websix_media_can_fullscreen(const WebCore::Element&);
// core thread only: asks the interface to show (or close) the full screen player of the video; false when the element has none
bool websix_media_set_fullscreen(websix_core&, WebCore::Element&, bool on);

namespace WebCore {
class IntPoint;
class LocalFrame;
class ColorChooser;
class ColorChooserClient;
class Color;
class DateTimeChooser;
class DateTimeChooserClient;
class FileChooser;
class PopupMenu;
class PopupMenuClient;
}
// core thread only: page controls. a list, a file field and a date field become questions of the interface
// answered by id
Ref<WebCore::PopupMenu> websix_create_popup_menu(websix_core&, WebCore::PopupMenuClient&);
Ref<WebCore::DateTimeChooser> websix_create_date_chooser(websix_core&, WebCore::DateTimeChooserClient&);
void websix_open_file_panel(websix_core&, WebCore::FileChooser&);
Ref<WebCore::ColorChooser> websix_create_color_chooser(websix_core&, WebCore::ColorChooserClient&, const WebCore::Color&);
// core thread only: a tap on a select with multiple opens the interface list instead of reaching the page.
// true when the tap was taken
bool websix_tap_multiple_select(websix_core&, WebCore::LocalFrame&, const WebCore::IntPoint&);

void websix_core_message(websix_core&, const WTF::String&);
void websix_core_message(websix_core&, const char* utf8);
void core_download_event(websix_core&, bool started);
WebCore::PageConfiguration websix_page_configuration(websix_core&);
// carries the questions and positions of Geolocation between the page and the interface, installed once the
// page exists
void websix_geolocation_install(websix_core&);
void websix_notification_install(websix_core&);
// core thread only: the settings of the user, applied to the page again after each commit
void core_apply_options(websix_core&);
websix_core* core_create_popup(websix_core&, WebCore::LocalFrame&, bool keep_opener);
void core_nav_started(websix_core&, const WTF::URL&);
// core thread only: hands a followed link to the interface when another app should get it first. true when the
// navigation was taken: dropped for a scheme of another app, held in decision for a universal link
bool core_offer_external(websix_core&, const WebCore::NavigationAction&, const WebCore::ResourceRequest&, bool main_frame, bool may_wait, WTF::CompletionHandler<void(WebCore::PolicyAction)>& decision);
// core thread only: the same for a followed link whose server answers with the address of another app (apps.apple.com).
// true when the interface got it, the load then ends with code 14 and the shown page stays
bool core_offer_redirect(websix_core&, const WebCore::NavigationAction&, const WTF::URL&);
void core_nav_redirected(websix_core&, WebCore::LocalFrame&, const WTF::URL&);
// the entries the open document made itself, WebSixPageClient.cpp
int core_history_back_offset(websix_core&);
bool core_history_go_own(websix_core&, int offset);
bool core_history_leave(websix_core&, int offset);
void core_history_changed(websix_core&);
void core_nav_committed(websix_core&, const WTF::URL&);
void core_nav_finished(websix_core&);
void core_viewport_changed(websix_core&, float width);
void core_nav_failed(websix_core&, bool cancelled);
// the answer of the load was handed to the download manager: the page before it stays and its state comes back
void core_nav_downloaded(websix_core&);

// the core that shows the page, null for a page that no core owns. core thread only
websix_core* websix_core_for_page(const WebCore::Page*);
// asks the user for a name and a password for a load, the answer comes on the core thread and is empty when
// the user refused
void websix_core_ask_credentials(websix_core&, const WTF::String& host, int port, const WTF::String& realm, const WTF::String& scheme, bool secure, unsigned failures,
                                 std::function<void(std::optional<std::pair<WTF::String, WTF::String>>)>&& answer);
void core_set_title(websix_core&, const WTF::String&);
