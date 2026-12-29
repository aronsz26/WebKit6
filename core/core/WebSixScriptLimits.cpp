#include "config.h"
#include "WebSixScriptLimits.h"
#include "WebSixCoreInternal.h"
#include "WebSixSites.h"
#include "../websix_budget.h"
#include "../websix_font_unpack.h"
#include "../websix_log.h"
#include "CommonVM.h"
#include "JSDOMGlobalObject.h"
#include "CachedResourceLoader.h"
#include "ComposedTreeIterator.h"
#include "ContainerNodeInlines.h"
#include "DOMWrapperWorld.h"
#include "DocumentLoader.h"
#include "DocumentPage.h"
#include "DocumentResourceLoader.h"
#include "DocumentView.h"
#include "ElementChildIteratorInlines.h"
#include "ElementTraversal.h"
#include "HTMLBodyElement.h"
#include "HTMLCanvasElement.h"
#include "HTMLElement.h"
#include "HTMLFrameOwnerElement.h"
#include "HTMLHeadElement.h"
#include "HTMLIFrameElement.h"
#include "HTMLImageElement.h"
#include "HTMLLinkElement.h"
#include "LinkRelAttribute.h"
#include "HTMLNames.h"
#include "HTMLScriptElement.h"
#include "HTMLStyleElement.h"
#include "HTMLTextFormControlElement.h"
#include "HTMLVideoElement.h"
#include "LocalFrameInlines.h"
#include "LocalFrameView.h"
#include "NodeList.h"
#include "NodeTraversal.h"
#include "Page.h"
#include "RegistrableDomain.h"
#include "RenderElementInlines.h"
#include "RenderElementStyleInlines.h"
#include "RenderText.h"
#include "ScriptController.h"
#include "ShadowRoot.h"
#include "Text.h"
#include <JavaScriptCore/JSLock.h>
#include <JavaScriptCore/VM.h>
#include <JavaScriptCore/Watchdog.h>
#include <wtf/CPUTime.h>
#include <wtf/NeverDestroyed.h>
#include <wtf/RAMSize.h>
#include <wtf/RunLoop.h>
#include <wtf/WeakPtr.h>
#include <wtf/text/StringBuilder.h>
#include <wtf/text/StringView.h>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <pthread.h>
#include <map>
#include <set>
#include <string>

using namespace WebCore;

static const char bitmovin_player[] =
#include "websix_bitmovin_script.inc"
;

namespace WebCore {
extern bool (*websixRefusesInlineScript)(Document&, size_t);
extern bool (*websixRefusesScriptAgain)(Document&, const URL&, size_t);
extern void* (*websixUnpackFont)(const void*, size_t, size_t*);
}

namespace {

// set from the interface thread, read on the core thread
std::atomic<bool> limiting { true };
std::atomic<unsigned> waiting_tabs { 0 };
std::atomic<unsigned> script_limit { 0 };
std::atomic<unsigned> page_limit { 0 };
std::atomic<unsigned> seconds_limit { 0 };
std::atomic<unsigned> own_script_limit { 0 };
std::atomic<unsigned> own_page_limit { 0 };

// one of these as a label of the host: accounts.google.com, login.live.com
bool isSignInWord(StringView word)
{
    for (auto name : { "accounts"_s, "account"_s, "login"_s, "signin"_s, "logon"_s, "auth"_s, "oauth"_s, "oauth2"_s, "sso"_s, "idp"_s, "chat"_s, "chats"_s, "messages"_s, "messenger"_s }) {
        if (equalIgnoringASCIICase(word, name))
            return true;
    }
    return false;
}

// sites that are nothing without their scripts, unless the person says no
bool isAppHost(StringView host)
{
    for (auto site : { "youtube.com"_s, "youtube-nocookie.com"_s }) {
        if (host == site || (host.endsWith(site) && host[host.length() - site.length() - 1] == '.'))
            return true;
    }
    // the site itself does not count, chat.at is any site
    size_t dots = 0;
    for (auto character : host.codeUnits())
        dots += character == '.';
    for (auto label : host.split('.')) {
        if (dots-- < 2)
            break;
        if (isSignInWord(label))
            return true;
    }
    return false;
}

// a sign-in, a chat or a check for robots by its path: github.com/login, willhaben.at/iad/myprofile/chat
bool isAppPath(StringView path)
{
    for (auto part : path.split('/')) {
        auto word = part.toString().removeCharacters([](auto character) { return character == '-' || character == '_'; });
        if (auto dot = word.find('.'); dot != notFound)
            word = word.left(dot);
        if (isSignInWord(word))
            return true;
        for (auto name : { "signup"_s, "authorize"_s, "anmelden"_s, "inbox"_s, "nachrichten"_s, "messaging"_s, "captcha"_s, "challenge"_s, "checkpoint"_s }) {
            if (equalIgnoringASCIICase(word, name))
                return true;
        }
    }
    return false;
}

// a story in google news is a page of its own that only leads on by script. the front page is too much with the same scripts
bool isNewsLink(const URL& page)
{
    if (page.host() != "news.google.com"_s)
        return false;
    auto path = page.path();
    return path.startsWith("/read/"_s) || path.startsWith("/articles/"_s) || path.startsWith("/rss/articles/"_s);
}

// sites that nobody decided about: pages that were empty without them, and whatever is allowed in a private session. only kept in memory here
pthread_mutex_t passing_lock = PTHREAD_MUTEX_INITIALIZER;
std::set<std::string>& passing_sites(bool of_private_session)
{
    static auto* sites = new std::set<std::string>[2];
    return sites[of_private_session];
}

bool allowed_for_now(const std::string& host)
{
    pthread_mutex_lock(&passing_lock);
    auto& sites = passing_sites(websix_private_session());
    bool found = sites.count(host);
    pthread_mutex_unlock(&passing_lock);
    return found;
}

// in a private session what was chosen there counts before what is kept from the normal one. -1 when nothing was
std::map<std::string, bool>& private_choices()
{
    static auto* choices = new std::map<std::string, bool>;
    return *choices;
}

int private_choice(const std::string& host)
{
    if (!websix_private_session())
        return -1;
    pthread_mutex_lock(&passing_lock);
    auto found = private_choices().find(host);
    int choice = found == private_choices().end() ? -1 : found->second;
    pthread_mutex_unlock(&passing_lock);
    return choice;
}

bool allowed(const URL& page)
{
    auto host = page.host().utf8();
    std::string name(host.data(), host.length());
    if (name.empty())
        return false;
    if (int choice = private_choice(name); choice >= 0)
        return choice;
    // what somebody decided counts before what was only tried
    auto grant = WebSixSites::getForHost(WEBSIX_SITE_LARGE_SCRIPTS, name);
    if (grant != WEBSIX_GRANT_NONE)
        return grant == WEBSIX_GRANT_ALLOW;
    if (allowed_for_now(name))
        return true;
    return isAppHost(page.host()) || isAppPath(page.path()) || isNewsLink(page);
}

// a page may move on without loading anew, its address then says more than where it began
bool allowed(Page* page, const URL& firstParty)
{
    if (allowed(firstParty))
        return true;
    RefPtr frame = page ? page->localMainFrame() : nullptr;
    RefPtr document = frame ? frame->document() : nullptr;
    return document && allowed(document->url());
}

// the check has to show up for the person to solve it, on any page
bool isCaptcha(const URL& script)
{
    auto host = script.host();
    for (auto site : { "hcaptcha.com"_s, "challenges.cloudflare.com"_s, "captcha-delivery.com"_s, "arkoselabs.com"_s, "funcaptcha.com"_s, "geetest.com"_s, "friendlycaptcha.com"_s, "recaptcha.net"_s }) {
        if (host == site || (host.endsWith(site) && host[host.length() - site.length() - 1] == '.'))
            return true;
    }
    return (host == "www.google.com"_s || host == "www.gstatic.com"_s) && script.path().startsWith("/recaptcha/"_s);
}

void use_device_limits()
{
    if (script_limit.load())
        return;
    websix_device device;
    websix_device_info(&device);
    websix_script_limits limits;
    websix_script_limits_for(device.memory_mb, &limits);
    // the environment decides when it is set, for measuring what a site needs
    auto kilobytes = [](const char* name, unsigned otherwise) { auto* value = std::getenv(name); return value ? static_cast<unsigned>(std::atoi(value)) : otherwise; };
    page_limit = kilobytes("WEBSIX_SCRIPT_PAGE_KB", limits.page_kb) * 1024;
    own_page_limit = kilobytes("WEBSIX_SCRIPT_OWN_PAGE_KB", limits.own_page_kb) * 1024;
    own_script_limit = kilobytes("WEBSIX_SCRIPT_OWN_KB", limits.own_kb) * 1024;
    seconds_limit = limits.seconds;
    script_limit = kilobytes("WEBSIX_SCRIPT_KB", limits.script_kb) * 1024;
}

// the pages share one vm and the vm does not say whose script runs, so a page that is allowed lets all of them run
bool should_end(JSC::JSGlobalObject*, void*, void*)
{
    // a page that may take long still has to let go one day, and at once when a new tab waits for it. a check for robots went on for 25 minutes
    if (waiting_tabs.load() || websix_core_stalled_ms() > 45000)
        return true;
    if (!limiting.load())
        return false;
    bool end = true;
    websix_for_each_core([&](websix_core& core) {
        RefPtr frame = core.page ? core.page->localMainFrame() : nullptr;
        RefPtr document = frame ? frame->document() : nullptr;
        if (document && !core.suspended && allowed(document->url()))
            end = false;
    });
    if (end)
        websix_log(WEBSIX_LOG_INFO, "script", "a script ran for more than %u s and was ended", seconds_limit.load());
    return end;
}

// justice.gov puts six players in frames of its own, each with the same 681 kb check for robots: 640 mb. two frames of a page may run it
bool refuses_again(Document& document, const URL& script, size_t length)
{
    RefPtr page = document.page();
    auto* core = page && !document.isTopDocument() && limiting.load() && script.protocolIsInHTTPFamily() && length > script_limit.load() && !isCaptcha(script) ? websix_core_for_page(page.get()) : nullptr;
    if (!core)
        return false;
    auto& runs = core->large_runs.add(script.string(), 0).iterator->value;
    if (runs < 2 || allowed(page.get(), { })) {
        ++runs;
        return false;
    }
    // the menu offers to allow it
    ++core->skipped_scripts;
    websix_log(WEBSIX_LOG_INFO, "script", "a frame wanted a script of %zu KB once more", length / 1024);
    return true;
}

bool refuses_inline(Document& document, size_t length)
{
    RefPtr page = document.page();
    if (!page || !WebSixScriptLimits::refuses(page.get(), document.firstPartyForCookies(), length, 0, document.url())) {
        WebSixScriptLimits::took(page.get(), length, document.url());
        WebSixScriptLimits::ran(page.get(), document.url(), length);
        return false;
    }
    // the player is there, and the few lines that start it stand in the page. on the 4S newsmax.com has used everything up before them
    auto* core = document.isTopDocument() ? websix_core_for_page(page.get()) : nullptr;
    if (core && core->has_stand_in && length <= 32 * 1024 && core->stand_in_bytes + length <= 200 * 1024) {
        core->stand_in_bytes += length;
        WebSixScriptLimits::ran(page.get(), document.url(), length);
        return false;
    }
    WebSixScriptLimits::skipped(page.get(), document.url(), length);
    return true;
}

}

namespace WebSixScriptLimits {

void forgetPrivate()
{
    pthread_mutex_lock(&passing_lock);
    passing_sites(true).clear();
    private_choices().clear();
    pthread_mutex_unlock(&passing_lock);
}

static bool asksAboutCookies(const URL& script)
{
    auto host = script.host();
    for (auto word : { "cmp"_s, "consent"_s, "privacy"_s, "cookie"_s, "sourcepoint"_s, "didomi"_s, "usercentrics"_s, "onetrust"_s }) {
        if (host.containsIgnoringASCIICase(word))
            return true;
    }
    return false;
}

// enough to read came with the page itself, whether it is on the screen already does not matter
static bool bringsText(Document& document)
{
    unsigned letters = 0;
    RefPtr body = document.bodyOrFrameset();
    for (RefPtr<Node> node = body ? body->firstChild() : nullptr; node && letters < 600;) {
        if (is<HTMLScriptElement>(*node) || is<HTMLStyleElement>(*node) || node->hasTagName(HTMLNames::noscriptTag)) {
            node = NodeTraversal::nextSkippingChildren(*node, body.get());
            continue;
        }
        if (RefPtr text = dynamicDowncast<Text>(*node); text && !text->containsOnlyASCIIWhitespace())
            letters += text->length();
        node = NodeTraversal::next(*node, body.get());
    }
    return letters >= 600;
}

// the domain a page takes its style sheets from is its own too, whatever it is called: sinaimg.cn for sina.cn. the ones that serve everybody are not.
// only where there is nothing to read without its scripts: nytimes.com took twice as long with them
static bool isStyleHost(Document& document, const URL& script)
{
    RegistrableDomain domain { script };
    for (auto shared : { "jsdelivr.net"_s, "cloudflare.com"_s, "googleapis.com"_s, "gstatic.com"_s, "google.com"_s, "googletagmanager.com"_s, "unpkg.com"_s, "bootstrapcdn.com"_s, "jquery.com"_s, "typekit.net"_s, "fontawesome.com"_s, "facebook.net"_s, "hsforms.net"_s, "usercentrics.eu"_s }) {
        if (domain.string() == shared)
            return false;
    }
    RefPtr head = document.head();
    if (!head)
        return false;
    for (Ref link : childrenOfType<HTMLLinkElement>(*head)) {
        if (LinkRelAttribute(document, link->rel()).isStyleSheet && domain.matches(link->href()))
            return true;
    }
    return false;
}

// from the site itself or from a host that carries its name: telex.hu, img.chefkoch-cdn.de, github.githubassets.com. the dialog about cookies may come
// from there too, cmp.heise.de, and is not what the page is read for
static bool isOwnScript(Page* page, const URL& firstParty, const URL& script)
{
    URL site = firstParty;
    if (RefPtr frame = page ? page->localMainFrame() : nullptr; frame && frame->document())
        site = frame->document()->url();
    if (site.host().isEmpty() || asksAboutCookies(script))
        return false;
    RegistrableDomain domain { site };
    if (domain.matches(script))
        return true;
    auto name = StringView { domain.string() };
    name = name.left(name.find('.'));
    if (name.length() >= 3) {
        for (auto label : script.host().split('.')) {
            if (label.startsWithIgnoringASCIICase(name))
                return true;
        }
    }
    RefPtr frame = page ? page->localMainFrame() : nullptr;
    RefPtr document = frame ? frame->document() : nullptr;
    return document && isStyleHost(*document, script) && !bringsText(*document);
}

// a page that is nothing but the question about cookies, derstandard.at/consent, has no other way on than its dialog. on pages that show their text
// under such a dialog it stays out like any large script
static bool isConsentDialog(const URL& firstParty, const URL& script)
{
    if (!firstParty.path().containsIgnoringASCIICase("consent"_s))
        return false;
    return asksAboutCookies(script);
}

bool refuses(Page* page, const URL& firstParty, size_t bytes, size_t counted, const URL& script)
{
    if (!limiting.load())
        return false;
    if (bytes <= 512 * 1024 && isConsentDialog(firstParty, script))
        return false;
    if (isCaptcha(script))
        return false;
    use_device_limits();
    auto* core = page ? websix_core_for_page(page) : nullptr;
    // jutarnji.hr computes for a minute with small scripts of thirty others and answers no finger. what comes late is not what the page is read for
    static const double patience = ramSize() < 700 * MB ? 18 : ramSize() < 1700 * MB ? 14 : 0;
    if (!counted && patience && core && core->state == WEBSIX_LOAD_LOADING && core->cpu_at_commit && CPUTime::forCurrentThread().seconds() - core->cpu_at_commit > patience && !isOwnScript(page, firstParty, script))
        return !allowed(page, firstParty);
    size_t taken = core && core->script_bytes > counted ? core->script_bytes - counted : 0;
    if (bytes <= script_limit.load() && taken + bytes <= page_limit.load())
        return false;
    if (bytes <= own_script_limit.load() && taken + bytes <= own_page_limit.load() && isOwnScript(page, firstParty, script))
        return false;
    // what the site took beyond the common limit is not held against the others, they keep half of it
    if (core && bytes <= script_limit.load() && !isOwnScript(page, firstParty, script)) {
        size_t others = taken > core->own_script_bytes ? taken - core->own_script_bytes : 0;
        if (others + bytes <= page_limit.load() / 2)
            return false;
    }
    return !allowed(page, firstParty);
}

static void take(websix_core& core, Page* page, size_t bytes, const URL& script)
{
    core.script_bytes += bytes;
    if (isOwnScript(page, { }, script))
        core.own_script_bytes += bytes;
}

void took(Page* page, size_t bytes, const URL& script, size_t* own)
{
    if (isCaptcha(script))
        return;
    if (auto* core = page ? websix_core_for_page(page) : nullptr) {
        size_t before = core->own_script_bytes;
        take(*core, page, bytes, script);
        if (own)
            *own += core->own_script_bytes - before;
    }
}

void gaveBack(Page* page, size_t bytes, size_t own)
{
    // the page may have begun to load something else, which starts at zero
    if (auto* core = page ? websix_core_for_page(page) : nullptr) {
        core->script_bytes -= std::min<size_t>(core->script_bytes, bytes);
        // what was the site's own when it was counted, the text of the page may have come since
        core->own_script_bytes -= std::min(core->own_script_bytes, own);
        core->own_script_bytes = std::min(core->own_script_bytes, core->script_bytes);
    }
}

void ran(Page* page, const URL& script, size_t bytes)
{
    static const bool trace = std::getenv("WEBSIX_SCRIPT_TRACE");
    if (!trace || !bytes)
        return;
    auto* core = page ? websix_core_for_page(page) : nullptr;
    auto address = script.string().left(150).utf8();
    websix_log(WEBSIX_LOG_INFO, "script", "took %zu KB, %zu KB on the page: %s", bytes / 1024, core ? core->script_bytes / 1024 : 0, address.data());
}

void skipped(Page* page, const URL& script, size_t bytes)
{
    unsigned count = 0;
    if (auto* core = page ? websix_core_for_page(page) : nullptr) {
        count = ++core->skipped_scripts;
        core->refused_scripts.add(script.string());
        // the pictures and the scrolling of a page are looked after when it has loaded. one that asks for its large scripts later gets that a moment after
        if (core->state == WEBSIX_LOAD_COMPLETE && !core->filling_pictures) {
            core->filling_pictures = true;
            RunLoop::mainSingleton().dispatchAfter(1_s, [page = WeakPtr { *page }] {
                auto* core = page ? websix_core_for_page(page.get()) : nullptr;
                if (!core)
                    return;
                core->filling_pictures = false;
                if (core->state == WEBSIX_LOAD_COMPLETE)
                    fillPictures(*core);
            });
        }
    }
    // krone.at brings seven hundred small ones after its budget is used up
    if (count > 20)
        return;
    auto host = script.host().utf8();
    websix_log(WEBSIX_LOG_INFO, "script", "skipped a script of %zu KB or more from %s", bytes / 1024, host.data());
}

bool refusedBefore(Page* page, const URL& script)
{
    auto* core = page ? websix_core_for_page(page) : nullptr;
    return core && core->refused_scripts.contains(script.string()) && !allowed(page, { });
}

const char* standIn(Page* page, const URL& firstParty, const URL& script)
{
    // the whole player of bitmovin in one file. its parts by themselves, bitmovinplayer-core.js, are asked for in another way
    if (!page || !script.protocolIsInHTTPFamily() || (!script.path().endsWith("/bitmovinplayer.js"_s) && !script.path().endsWith("/bitmovinplayer.min.js"_s)))
        return nullptr;
    // versions before 8 were made of other calls
    if (script.host() == "cdn.bitmovin.com"_s && !script.path().startsWith("/player/web/8"_s))
        return nullptr;
    // with large scripts allowed the real one comes, but on these phones its play buttons do nothing (newsmax.com)
    static constexpr size_t usual = 2000 * 1024;
    if (ramSize() >= 1700 * MB && !refuses(page, firstParty, usual, 0, script))
        return nullptr;
    if (auto* core = websix_core_for_page(page))
        core->has_stand_in = true;
    return bitmovin_player;
}

static websix_core* wasmCore(JSDOMGlobalObject* global)
{
    auto* document = global ? dynamicDowncast<Document>(global->scriptExecutionContext()) : nullptr;
    return document && document->page() ? websix_core_for_page(document->page()) : nullptr;
}

void wasmWorked(JSDOMGlobalObject* global, double seconds)
{
    if (auto* core = wasmCore(global))
        core->wasm_seconds += seconds;
}

void reset(websix_core& core)
{
    core.refused_scripts.clear();
    core.script_bytes = 0;
    core.own_script_bytes = 0;
    core.has_stand_in = false;
    core.stand_in_bytes = 0;
    core.cpu_at_commit = CPUTime::forCurrentThread().seconds();
    core.input_at_commit = core.last_input_ms.load();
    core.wasm_seconds = 0;
    core.empty_page = 0;
    core.had_content = false;
    core.skipped_scripts = 0;
}

// pages leave their pictures to a script. without it the address still stands in the page: in a data attribute, in what
// the page keeps for browsers without scripts, or on an element only the script knows. a picture that is there stays as it is
static constexpr auto pictures = R"js((function () {
    var empty = function (img) { var src = img.getAttribute('src'); return !src || /^(data:|about:)/.test(src) || (img.complete && img.naturalWidth === 1); };
    var each = function (root, selector, visit) { Array.prototype.forEach.call(root.querySelectorAll(selector), visit); };
    var first = function (element, names) { for (var i = 0; i < names.length; ++i) { var value = element.getAttribute(names[i]); if (value) return value; } return null; };
    var sources = ['data-src', 'data-lazy-src', 'data-original', 'data-lazy'], sets = ['data-srcset', 'data-lazy-srcset'];
    each(document, 'img', function (img) {
        var src = first(img, sources), set = first(img, sets), around = img.parentNode && img.parentNode.tagName === 'PICTURE' ? img.parentNode : null;
        if ((!src && !set && !(around && around.querySelector('source[data-srcset],source[data-lazy-srcset]'))) || !empty(img) || img.getAttribute('srcset')) return;
        img.loading = 'lazy';
        if (around)
            each(around, 'source', function (source) { var own = first(source, sets); if (own) source.setAttribute('srcset', own); });
        if (set && /\s[\d.]+[wx]/.test(set)) img.setAttribute('srcset', set);
        if (src) img.setAttribute('src', src);
        img.style.opacity = 1;
    });
    // google keeps the addresses of its result pictures in a list that its large script goes through
    each(document, 'script:not([src])', function (script) {
        var list = /\bgoogle\.ldi=(\{[^}]*\})/.exec(script.textContent);
        if (!list) return;
        try { list = JSON.parse(list[1]); } catch (error) { return; }
        Object.keys(list).forEach(function (id) {
            var img = document.getElementById(id);
            if (img && img.tagName === 'IMG' && empty(img)) { img.loading = 'lazy'; img.src = list[id]; }
        });
    });
    // a rule that takes away every element of a kind, pictures aside
    var hides = /(^|[,}])\s*(\*|html|body|main|section|article|table|div|span|p|ul|a)\s*(,[^{}]*)?\{[^}]*(display\s*:\s*none|visibility\s*:\s*hidden)/i;
    each(document, 'noscript', function (element) {
        if (!/<(style|img|picture)/i.test(element.textContent)) return;
        var inside = new DOMParser().parseFromString(element.textContent, 'text/html');
        // google hides its whole page there and sends the browser on. a page that ran its small scripts needs none of that
        if (inside.querySelector('meta[http-equiv=refresh i]')) return;
        each(inside, 'style', function (style) { if (hides.test(style.textContent)) return; var own = document.createElement('style'); own.textContent = style.textContent; document.head.appendChild(own); });
        var only = inside.body.children;
        if (only.length !== 1 || !/^(IMG|PICTURE)$/.test(only[0].tagName) || !element.parentNode) return;
        var before = element.previousElementSibling, shown = before && (before.tagName === 'IMG' ? before : before.tagName === 'PICTURE' ? before.querySelector('img') : null);
        if (shown && !empty(shown)) return;
        var kept = only[0].tagName === 'IMG' ? only[0] : only[0].querySelector('img');
        // a picture of one point counts visitors. asked before the copy, which begins to load as soon as it exists
        if (!kept || kept.getAttribute('width') === '1' || kept.getAttribute('height') === '1') return;
        kept.setAttribute('loading', 'lazy');
        var copy = document.importNode(only[0], true);
        if (shown) before.style.display = 'none';
        element.parentNode.insertBefore(copy, element);
    });
    each(document, ':not(:defined)[src]', function (element) {
        var src = element.getAttribute('src');
        if (!/\.(jpe?g|png|webp|gif|avif)([?#]|$)/i.test(src)) return;
        var img = element.querySelector('img');
        if (img && !empty(img)) return;
        if (!img) element.appendChild(img = document.createElement('img'));
        img.loading = 'lazy';
        img.alt = element.getAttribute('alt') || '';
        img.style.cssText += ';display:block;width:100%;height:auto;opacity:1';
        img.src = src;
    });
    // the player of youtube in another site is too much and stays black: its picture instead, a tap opens the video there
    var players = function (root) {
        each(root, 'iframe', function (frame) {
            var inside = null, video = /^https?:\/\/www\.youtube(-nocookie)?\.com\/embed\/([\w-]{11})(?=[?#]|$)/.exec(frame.src);
            if (!video) {
                try { inside = frame.contentDocument; } catch (error) { }
                if (inside && inside !== root) players(inside);
                return;
            }
            if (frame.hasAttribute('srcdoc') || (window.websixLeftOut || []).indexOf('www.youtube' + (video[1] || '') + '.com') < 0) return;
            if (frame.hasAttribute('sandbox') && !/\ballow-top-navigation\b/.test(frame.getAttribute('sandbox'))) return;
            var start = /[?&]start=(\d+)/.exec(frame.src);
            frame.srcdoc = '<!doctype html><a target="_top" aria-label="YouTube" href="https://www.youtube.com/watch?v=' + video[2] + (start ? '&amp;t=' + start[1] : '') +
                '" style="position:absolute;top:0;left:0;width:100%;height:100%;background:#000 url(https://i.ytimg.com/vi/' + video[2] + '/hqdefault.jpg) center/cover">' +
                '<span style="position:absolute;left:50%;top:50%;width:64px;height:44px;margin:-22px 0 0 -32px;border-radius:10px;background:rgba(0,0,0,.7)">' +
                '<span style="position:absolute;left:25px;top:12px;border:solid transparent;border-width:10px 0 10px 17px;border-left-color:#fff"></span></span></a>';
            // the page puts another video there
            var picture = frame.srcdoc, changes = new MutationObserver(function () {
                changes.disconnect();
                if (frame.srcdoc === picture) frame.removeAttribute('srcdoc');
            });
            changes.observe(frame, { attributes: true, attributeFilter: ['src', 'srcdoc'] });
        });
    };
    players(document);
    // boxes that shimmer until the script brings their content would do so for ever, each one a layer of its own
    var endless = document.getAnimations().filter(function (animation) { return animation.effect && animation.effect.getTiming().iterations === Infinity; });
    // the ones of an advertisement that never comes too, however few: cnn.com keeps a processor busy with them. a rule catches the places further
    // down, only for what is drawn behind a place and only by its own name, anything wider could hide what fades in
    var advert = /^(ads?|advert(isement)?)[-_]?(slot|unit|placeholder)s?$/i, rules = {};
    endless.forEach(function (animation) {
        var target = animation.effect.target, pseudo = animation.effect.pseudoElement;
        var names = target && target.classList ? Array.prototype.filter.call(target.classList, function (name) { return advert.test(name); }) : [];
        if (pseudo) names.forEach(function (name) { rules['.' + CSS.escape(name) + pseudo] = 1; });
        if (names.length || target && advert.test(target.id) || endless.length > 12) animation.cancel();
    });
    rules = Object.keys(rules);
    if (rules.length) {
        var still = document.createElement('style');
        still.textContent = rules.join(',') + '{animation:none!important}';
        (document.head || document.documentElement).appendChild(still);
    }
    // a page stops scrolling when it opens a dialog. where the script of the dialog was left out nothing is ever shown and the page stays as it is
    // (heise.de and the question about cookies): it scrolls again when it is held and nothing lies over it a moment later
    if (window.websixHeld) return;
    window.websixHeld = true;
    var root = document.documentElement, waiting = 0;
    // the dialog may be a frame of its own whose script was left out: it covers the page, shows nothing and has nothing to close it with
    var empty_dialog = null;
    var left = function (element) {
        var frames = element.tagName === 'IFRAME' ? [element] : element.querySelectorAll('iframe');
        return frames.length === 1 && Array.prototype.some.call(frames, function (frame) {
            var host = /^https?:\/\/([^\/:?#]+)/.exec(frame.src);
            return host && (window.websixLeftOut || []).indexOf(host[1]) >= 0;
        });
    };
    var covered = function () {
        empty_dialog = null;
        return [[0.5, 0.5], [0.5, 0.25], [0.5, 0.75]].some(function (at) {
            for (var element = document.elementFromPoint(innerWidth * at[0], innerHeight * at[1]); element && element !== document.body && element !== root; element = element.parentElement) {
                if (left(element)) { empty_dialog = element; continue; }
                var box = element.getBoundingClientRect();
                if (box.width * box.height < innerWidth * innerHeight * 0.2) continue;
                if (element.tagName === 'DIALOG' || getComputedStyle(element).position === 'fixed') return true;
            }
            return false;
        });
    };
    var release = function () {
        waiting = 0;
        var body = document.body;
        if (!body) return;
        var own = getComputedStyle(body), fixed = own.position === 'fixed';
        var held = fixed || own.overflowY === 'hidden' || getComputedStyle(root).overflowY === 'hidden';
        if (!held || Math.max(body.scrollHeight, root.scrollHeight) < innerHeight * 1.2) return;
        // an advertisement may lie over it for now. the finger that closes it does not touch the page itself, so the next tap asks again
        if (covered()) return document.addEventListener('click', tapped, { capture: true, passive: true, once: true });
        if (empty_dialog) empty_dialog.style.setProperty('display', 'none', 'important');
        if (root.getBoundingClientRect().height <= innerHeight * 1.01) root.style.setProperty('height', 'auto', 'important');
        [root, body].forEach(function (element) { element.style.setProperty('overflow', 'visible', 'important'); });
        if (fixed) body.style.setProperty('position', 'static', 'important');
    };
    var later = function (delay) { if (waiting) clearTimeout(waiting); waiting = setTimeout(release, delay); };
    var tapped = function () { later(800); };
    var watcher = new MutationObserver(function () { later(2500); });
    [root, document.body].forEach(function (element) { if (element) watcher.observe(element, { attributes: true, attributeFilter: ['class', 'style'] }); });
    later(2500);
})())js"_s;

static bool isHostCharacter(char16_t character) { return isASCIIAlphanumeric(character) || character == '.' || character == '-' || character == '_'; }

void fillPictures(websix_core& core)
{
    if (!core.skipped_scripts.load())
        return;
    RefPtr frame = core.page ? core.page->localMainFrame() : nullptr;
    if (!frame)
        return;
    static NeverDestroyed<Ref<DOMWrapperWorld>> world { DOMWrapperWorld::create(commonVM(), DOMWrapperWorld::Type::User, "websix-pictures"_s) };
    // the world has no window until a script runs in it
    frame->script().executeUserAgentScriptInWorldIgnoringException(world.get(), "0"_s, false);
    StringBuilder hosts;
    hosts.append("window.websixLeftOut=["_s);
    for (auto& address : core.refused_scripts) {
        auto host = URL { address }.host().toString();
        // a host is letters, digits, dots and dashes, anything else has no place in a script
        if (!host.isEmpty() && host.containsOnly<isHostCharacter>())
            hosts.append('\'', host, "',"_s);
    }
    hosts.append("]"_s);
    frame->script().executeUserAgentScriptInWorldIgnoringException(world.get(), hosts.toString(), false);
    frame->script().executeUserAgentScriptInWorldIgnoringException(world.get(), pictures, false);
}

// also what stands in the shadow trees of its elements, msn.com is made of them
static bool hasLittleText(ContainerNode& root, unsigned most = 40)
{
    unsigned letters = 0;
    protect(root.document())->updateLayoutIgnorePendingStylesheets();
    for (auto& node : composedTreeDescendants(root)) {
        RefPtr text = dynamicDowncast<Text>(node);
        if (!text || !text->renderer() || text->renderer()->style().usedVisibility() != Visibility::Visible)
            continue;
        for (auto character : StringView(text->data()).codeUnits()) {
            if (!isASCIIWhitespace(character) && ++letters > most)
                return false;
        }
    }
    return true;
}

// a frame that has loaded and shows nothing. rollingstone.com puts one over all of the page when it misses a script
static bool isEmptyFrame(Element& element)
{
    RefPtr owner = dynamicDowncast<HTMLFrameOwnerElement>(element);
    RefPtr document = owner ? owner->contentDocument() : nullptr;
    if (!document || document->readyState() != Document::ReadyState::Complete)
        return false;
    RefPtr body = document->body();
    // a picture of its own has none
    if (!body)
        return document->isHTMLDocument();
    auto shows = document->querySelector("img,svg,video,canvas,input,button,textarea,select,iframe,object,embed"_s);
    return !shows.hasException() && !shows.releaseReturnValue() && hasLittleText(*body, 0);
}

// microsoft.com keeps its pictures under a body that nobody sees until its script is there
static bool isSeen(Element& element)
{
    if (auto* renderer = element.renderer(); renderer && renderer->style().usedVisibility() != Visibility::Visible)
        return false;
    for (RefPtr parent = &element; parent; parent = parent->parentElementInComposedTree()) {
        if (parent->renderer() && parent->renderer()->opacity() <= 0.1f)
            return false;
    }
    return true;
}

// a logo in the middle, grey boxes or a field alone are not a page yet, a large picture is one. the field of bing.com does nothing without its script
static bool showsSomething(Document& document)
{
    RefPtr view = document.view();
    if (!view)
        return true;
    float screen = static_cast<float>(view->layoutWidth()) * view->layoutHeight();
    // measuring may lay out the page, so not while going through it
    Vector<Ref<Element>> found;
    for (auto& node : composedTreeDescendants(document)) {
        if (is<HTMLImageElement>(node) || is<HTMLVideoElement>(node) || is<HTMLCanvasElement>(node) || is<HTMLIFrameElement>(node))
            found.append(downcast<Element>(node));
        if (found.size() == 400)
            break;
    }
    for (auto& element : found) {
        auto box = element->boundingClientRect();
        if (box.width() * box.height() > screen * 0.2f && isSeen(element) && !isEmptyFrame(element))
            return true;
    }
    return false;
}

static bool showsByItself(Element& element)
{
    // a turning wheel or an icon is not the page yet, bmw-motorrad.com.cn
    if (element.isSVGElement() || is<HTMLImageElement>(element) || is<HTMLCanvasElement>(element)) {
        auto box = element.boundingClientRect();
        return box.width() * box.height() > 64 * 64;
    }
    // nor is a video that has no picture so far
    if (RefPtr video = dynamicDowncast<HTMLVideoElement>(element); video && video->readyState() < HTMLMediaElement::HAVE_CURRENT_DATA && !video->hasAttributeWithoutSynchronization(HTMLNames::posterAttr))
        return false;
    if (isEmptyFrame(element))
        return false;
    for (auto tag : { "IMG"_s, "VIDEO"_s, "CANVAS"_s, "INPUT"_s, "BUTTON"_s, "TEXTAREA"_s, "SELECT"_s, "IFRAME"_s, "OBJECT"_s }) {
        if (equalIgnoringASCIICase(element.localName(), tag))
            return true;
    }
    for (RefPtr child = element.firstChild(); child; child = child->nextSibling()) {
        if (child->isTextNode() && !child->nodeValue().containsOnly<isASCIIWhitespace>())
            return true;
    }
    // grey boxes with a shine going over them wait for their text
    auto* renderer = element.renderer();
    return renderer && std::ranges::any_of(renderer->style().backgroundLayers().usedValues(), [](auto& layer) {
        RefPtr image = layer.image().tryStyleImage();
        return image && !image->isGradientImage();
    });
}

// the text can be there and not be shown: github.com waits for a script with 2900 letters under a white screen. looks at points of the first screen
// under the bar that nearly all pages have at the top. t-online.de lays an empty link over every picture, so it looks through what has no color
static bool showsAt(TreeScope& scope, double x, double y)
{
    for (auto& element : scope.elementsFromPoint(x, y)) {
        // from inside a shadow tree what lies around it is named too
        if (&element->treeScope() != &scope || !isSeen(element))
            continue;
        if (showsByItself(element))
            return true;
        if (RefPtr shadow = element->shadowRoot(); shadow && shadow->mode() != ShadowRootMode::UserAgent && showsAt(*shadow, x, y))
            return true;
        // nothing below this one comes through
        if (auto* renderer = element->renderer(); renderer && renderer->style().visitedDependentBackgroundColor().alphaAsFloat() > 0.9f)
            return false;
    }
    return false;
}

static bool firstScreenIsBlank(Document& document, unsigned most)
{
    RefPtr view = document.view();
    if (!view || !document.hasLivingRenderTree() || view->layoutWidth() <= 0 || view->layoutHeight() <= 0)
        return false;
    constexpr int columns = 8, rows = 14;
    unsigned seen = 0;
    for (int i = columns * 2; i < columns * rows; ++i) {
        if (showsAt(document, (i % columns + 0.5) * view->layoutWidth() / columns, (i / columns + 0.5) * view->layoutHeight() / rows) && ++seen > most)
            return false;
    }
    return true;
}

// a load of its own would take it away
static bool somethingIsWritten(Document& document)
{
    for (auto& node : composedTreeDescendants(document)) {
        if (RefPtr field = dynamicDowncast<HTMLTextFormControlElement>(node); field && field->wasEverChangedByUserEdit())
            return true;
    }
    return false;
}

enum class Look { White, Early, Late };

static void lookForEmptyPage(WeakPtr<Page> page, ScriptExecutionContextIdentifier asked, long long touched, Look look, bool again)
{
    auto* core = page ? websix_core_for_page(page.get()) : nullptr;
    RefPtr frame = core && core->state == WEBSIX_LOAD_COMPLETE && core->skipped_scripts.load() && !core->empty_page ? page->localMainFrame() : nullptr;
    RefPtr document = frame ? frame->document() : nullptr;
    // the body itself may be gone, nikkansports.com
    RefPtr body = document && document->identifier() == asked ? document->documentElement() : nullptr;
    // what a form was sent to is never loaded twice
    if (!body || !document->loader() || document->loader()->request().httpMethod() != "GET"_s)
        return;
    // who taps on a page that shows nothing still waits for it. further down, with a field open or something written it stays
    bool used = document->hasHadUserInteraction() || core->last_input_ms.load() != touched;
    if (used) {
        if (RefPtr view = document->view(); view && view->scrollPosition().y() > view->layoutHeight())
            return;
        if (is<HTMLTextFormControlElement>(document->focusedElement()) || somethingIsWritten(*document))
            return;
    }
    if (look == Look::White) {
        if (!hasLittleText(*body, 0) || document->cachedResourceLoader().requestCount())
            return;
        auto picture = document->querySelector("img,svg,video,canvas,input"_s);
        if (picture.hasException() || picture.releaseReturnValue() || !firstScreenIsBlank(*document, 0))
            return;
    } else if (look == Look::Early) {
        // docusign.com lays a white sheet over all of it until its script is there
        if (document->cachedResourceLoader().requestCount() || !firstScreenIsBlank(*document, 0))
            return;
    } else {
        bool sparse = !used && hasLittleText(*body) && !showsSomething(*document);
        if (!sparse && !firstScreenIsBlank(*document, ramSize() < 700 * MB ? 0 : 3))
            return;
    }
    // pictures that take turns fade out for a moment, instructure.com
    if (!again) {
        RunLoop::mainSingleton().dispatchAfter(1200_ms, [=] { lookForEmptyPage(page, asked, touched, look, true); });
        return;
    }
    core->empty_input_ms = touched;
    core->empty_page = used ? 2 : 1;
    websix_log(WEBSIX_LOG_INFO, "script", "the page stays empty without its large scripts");
}

void noteEmptyPage(websix_core& core)
{
    // small scripts may still bring something, a page with a logo gets more time than a white one. adobe.com asks for its large ones after it has loaded
    for (int seconds : { 2, 4, 7, 14 }) {
        RefPtr shown = core.page->localMainFrame() ? core.page->localMainFrame()->document() : nullptr;
        if (!shown)
            return;
        RunLoop::mainSingleton().dispatchAfter(Seconds(seconds), [look = seconds == 2 ? Look::White : seconds == 4 ? Look::Early : Look::Late, page = WeakPtr { *core.page }, asked = shown->identifier(), touched = static_cast<long long>(core.last_input_ms.load())] {
            lookForEmptyPage(page, asked, touched, look, false);
        });
    }
}

// where next.js keeps the whole page
static RefPtr<Element> contentRoot(Document& document) { return document.getElementById(AtomString("__next"_s)); }

void noteContent(websix_core& core)
{
    if (core.had_content || core.bare)
        return;
    RefPtr frame = core.page ? core.page->localMainFrame() : nullptr;
    RefPtr document = frame ? frame->document() : nullptr;
    RefPtr root = document ? contentRoot(*document) : nullptr;
    unsigned elements = 0;
    if (root) {
        for (RefPtr next = ElementTraversal::firstWithin(*root); next && elements < 60; next = ElementTraversal::next(*next, root.get()))
            ++elements;
    }
    core.had_content = elements >= 60;
}

void noteGivenUp(websix_core& core)
{
    if (core.bare)
        return;
    for (int seconds : { 1, 4, 9, 18, 32 }) {
        RefPtr shown = core.page->localMainFrame() ? core.page->localMainFrame()->document() : nullptr;
        if (!shown)
            return;
        RunLoop::mainSingleton().dispatchAfter(Seconds(seconds), [page = WeakPtr { *core.page }, asked = shown->identifier()] {
            auto* core = page ? websix_core_for_page(page.get()) : nullptr;
            RefPtr frame = core && core->state == WEBSIX_LOAD_COMPLETE && !core->bare && !core->bare_next ? page->localMainFrame() : nullptr;
            RefPtr document = frame ? frame->document() : nullptr;
            RefPtr body = document && document->identifier() == asked ? document->body() : nullptr;
            if (!body || !document->loader() || document->loader()->request().httpMethod() != "GET"_s)
                return;
            // next.js, zendesk.com wants WebGL and does not ask whether there is any. older ones leave nothing, newer ones this text in every language
            RefPtr root = contentRoot(*document);
            if (!core->had_content || !root || root->firstElementChild()) {
                auto text = body->innerText();
                // version 16 says it with "This page couldn't load", costco.com and ubisoft.com
                if (text.length() > 400 || (!text.contains("client-side exception has occurred"_s) && !text.contains("Reload to try again, or go back"_s)))
                    return;
            }
            // the person has gone on already
            pthread_mutex_lock(&core->lock);
            bool pending = core->shared.loads_requested != core->shared.loads_started;
            pthread_mutex_unlock(&core->lock);
            if (core->closing || pending || somethingIsWritten(*document))
                return;
            websix_log(WEBSIX_LOG_INFO, "script", "the page gave up over an error, it comes again without scripts");
            core->bare_next = true;
            websix_core_load_again(core);
        });
    }
}

void tabWaits(bool waits)
{
    if (waits)
        ++waiting_tabs;
    else
        --waiting_tabs;
}

bool endsNow() { return should_end(nullptr, nullptr, nullptr); }

bool wasmIsOver(JSDOMGlobalObject* global, double running)
{
    static const double most = ramSize() < 1700 * MB ? 8 : 0;
    auto* core = most ? wasmCore(global) : nullptr;
    if (!core || core->wasm_seconds + running < most || !limiting.load() || core->last_input_ms.load() != core->input_at_commit || allowed(core->page.get(), { }))
        return false;
    websix_log(WEBSIX_LOG_INFO, "script", "webassembly ran for more than %.0f s and was ended", most);
    return true;
}

void installTimeLimit()
{
    use_device_limits();
    websixRefusesInlineScript = refuses_inline;
    websixRefusesScriptAgain = refuses_again;
    websixUnpackFont = websix_font_unpack;
    if (!seconds_limit.load())
        return;
    Ref vm = commonVM();
    JSC::JSLockHolder lock(vm.get());
    vm->ensureWatchdog().setTimeLimit(Seconds(seconds_limit.load()), should_end);
}

}

extern "C" void websix_set_large_scripts(int enabled) { limiting = !enabled; }

extern "C" void websix_large_scripts_set_site(const char* host, int allow)
{
    if (!host || !*host)
        return;
    bool hidden = websix_private_session();
    pthread_mutex_lock(&passing_lock);
    if (hidden)
        private_choices()[host] = allow;
    else if (!allow)
        passing_sites(false).erase(host);
    pthread_mutex_unlock(&passing_lock);
    if (hidden)
        return;
    if (allow)
        WebSixSites::remember(WEBSIX_SITE_LARGE_SCRIPTS, host, WEBSIX_GRANT_ALLOW);
    else if (isAppHost(String::fromUTF8(host)))
        WebSixSites::remember(WEBSIX_SITE_LARGE_SCRIPTS, host, WEBSIX_GRANT_DENY);
    else
        websix_site_remove(WEBSIX_SITE_LARGE_SCRIPTS, host);
}

extern "C" void websix_large_scripts_pass_site(const char* host)
{
    pthread_mutex_lock(&passing_lock);
    if (host)
        passing_sites(websix_private_session()).insert(host);
    else
        passing_sites(false).clear();
    pthread_mutex_unlock(&passing_lock);
}

extern "C" int websix_large_scripts_site(const char* host)
{
    if (!host || !*host)
        return 0;
    if (int choice = private_choice(host); choice >= 0)
        return choice;
    auto grant = WebSixSites::getForHost(WEBSIX_SITE_LARGE_SCRIPTS, host);
    return grant == WEBSIX_GRANT_ALLOW || (grant == WEBSIX_GRANT_NONE && (allowed_for_now(host) || isAppHost(String::fromUTF8(host)))) ? 1 : 0;
}

extern "C" int websix_core_empty_page(websix_core* core)
{
    int empty = core ? core->empty_page.load() : 0;
    return empty == 1 && core->last_input_ms.load() != core->empty_input_ms.load() ? 2 : empty;
}

extern "C" unsigned websix_core_skipped_scripts(websix_core* core)
{
    return core ? core->skipped_scripts.load() : 0;
}
