#include "config.h"
#include "WebSixCookies.h"
#include "websix_core.h"
#include "WebSixCoreThread.h"
#include "WebSixPrivateSession.h"
#include "CookieJar.h"
#include "CookieJarDB.h"
#include "CurlResponse.h"
#include "NetworkStorageSession.h"
#include "ResourceRequest.h"
#include "SameSiteInfo.h"
#include <pal/SessionID.h>
#include <array>
#include <atomic>
#include <pthread.h>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <wtf/NeverDestroyed.h>
#include <wtf/text/StringToIntegerConversion.h>

using namespace WebCore;

namespace {

pthread_mutex_t path_lock = PTHREAD_MUTEX_INITIALIZER;
// core thread only, read when the store is created and set by the settings
bool third_party_blocked { false };
bool session_created { false };
std::atomic<void (*)(const websix_cookie*, int)> cookie_observer { nullptr };
std::string& store_path()
{
    static std::string* path = new std::string;
    return *path;
}

}

namespace WebSixCookies {

NetworkStorageSession& session()
{
    static NetworkStorageSession* storage = [] {
        // an ephemeral id only picks the in memory database for the constructor, the file replaces it below
        auto* result = new NetworkStorageSession(PAL::SessionID::generateEphemeralSessionID());
        pthread_mutex_lock(&path_lock);
        std::string path = store_path();
        pthread_mutex_unlock(&path_lock);
        if (!path.empty())
            result->setCookieDatabase(makeUniqueRef<CookieJarDB>(String::fromUTF8(path.c_str())));
        result->setCookieAcceptPolicy(third_party_blocked ? CookieAcceptPolicy::OnlyFromMainDocumentDomain : CookieAcceptPolicy::Always);
        session_created = true;
        return result;
    }();
    return *storage;
}

// private session cookies: an ephemeral id selects the in memory database and no file replaces it, so nothing
// reaches the profile
static NetworkStorageSession* private_store;

static NetworkStorageSession& privateSession()
{
    if (!private_store) {
        private_store = new NetworkStorageSession(PAL::SessionID::generateEphemeralSessionID());
        private_store->setCookieAcceptPolicy(third_party_blocked ? CookieAcceptPolicy::OnlyFromMainDocumentDomain : CookieAcceptPolicy::Always);
    }
    return *private_store;
}

NetworkStorageSession& current()
{
    return WebSixPrivateSession::active() ? privateSession() : session();
}

String requestHeader(const ResourceRequest& request, NetworkStorageSession* expected)
{
    if (!request.allowCookies())
        return { };
    auto& store = current();
    if (expected && expected != &store)
        return { };
    auto [value, secure] = store.cookieRequestHeaderFieldValue(request.firstPartyForCookies(), SameSiteInfo::create(request), request.url(), std::nullopt, std::nullopt,
        CookieJar::shouldIncludeSecureCookies(request.url()), ApplyTrackingPrevention::No, ShouldRelaxThirdPartyCookieBlocking::No, IsKnownCrossSiteTracker::No);
    return value;
}

String headerForURL(const URL& url)
{
    if (!url.isValid())
        return { };
    ResourceRequest request { URL { url } };
    request.setFirstPartyForCookies(url);
    return requestHeader(request);
}

void receive(const ResourceRequest& request, const CurlResponse& response, NetworkStorageSession& store)
{
    if (!request.allowCookies() || &store != &current())
        return;
    bool changed = false;
    constexpr auto prefix = "set-cookie:"_s;
    for (auto& line : response.headers) {
        if (line.length() > prefix.length() && line.startsWithIgnoringASCIICase(prefix)) {
            store.setCookiesFromHTTPResponse(request.firstPartyForCookies(), request.url(), line.substring(prefix.length()).trim(isASCIIWhitespace<char16_t>));
            changed = true;
        }
    }
    if (changed)
        tellObserver(request.url());
}

void put(const Cookie& cookie)
{
    current().setCookie(cookie);
}

void tellObserver(const URL& url)
{
    auto observer = cookie_observer.load();
    if (!observer || !url.isValid() || WebSixPrivateSession::active())
        return;
    auto found = current().cookieDatabase().searchCookies(url, url, std::nullopt, url.protocolIs("https"_s) ? std::nullopt : std::optional<bool>(false), std::nullopt);
    if (!found || found->isEmpty())
        return;
    std::vector<std::array<CString, 4>> texts;
    std::vector<websix_cookie> list;
    texts.reserve(found->size());
    for (auto& cookie : *found) {
        texts.push_back({ cookie.name.utf8(), cookie.value.utf8(), cookie.domain.utf8(), cookie.path.utf8() });
        auto& text = texts.back();
        list.push_back({ text[0].data(), text[1].data(), text[2].data(), text[3].data(), cookie.session ? 0 : cookie.expires.value_or(0) / 1000, cookie.secure, cookie.httpOnly });
    }
    observer(list.data(), static_cast<int>(list.size()));
}

void setStorePath(const std::string& path)
{
    pthread_mutex_lock(&path_lock);
    store_path() = path;
    pthread_mutex_unlock(&path_lock);
}

void clear()
{
    session().deleteAllCookies([] { });
}

void clearPrivate()
{
    if (!private_store)
        return;
    // every private session gets its own. the empty old one stays, a late answer still points at it and must not end up in the next one
    private_store->deleteAllCookies([] { });
    private_store = nullptr;
}

void setThirdPartyBlocked(bool blocked)
{
    third_party_blocked = blocked;
    // the database opens through WTF's main thread, which does not exist before the first core: the store reads the flag when it is made
    auto policy = blocked ? CookieAcceptPolicy::OnlyFromMainDocumentDomain : CookieAcceptPolicy::Always;
    if (session_created)
        session().setCookieAcceptPolicy(policy);
    if (private_store)
        privateSession().setCookieAcceptPolicy(policy);
}

}

extern "C" void websix_cookies_set_observer(void (*observer)(const websix_cookie*, int))
{
    cookie_observer.store(observer);
}

static bool store_usable = false;
static Vector<Cookie>& waitingCookies()
{
    static NeverDestroyed<Vector<Cookie>> cookies;
    return cookies;
}

extern "C" void websix_cookies_put(const websix_cookie* list, int count)
{
    Vector<Cookie> cookies;
    for (int i = 0; list && i < count; ++i) {
        if (!list[i].name || !list[i].value || !list[i].domain || !*list[i].domain)
            continue;
        Cookie cookie;
        cookie.name = String::fromUTF8(list[i].name).isolatedCopy();
        cookie.value = String::fromUTF8(list[i].value).isolatedCopy();
        cookie.domain = String::fromUTF8(list[i].domain).isolatedCopy();
        cookie.path = list[i].path && *list[i].path ? String::fromUTF8(list[i].path).isolatedCopy() : "/"_s;
        cookie.session = list[i].expires <= 0;
        if (!cookie.session)
            cookie.expires = list[i].expires * 1000;
        cookie.secure = list[i].secure;
        cookie.httpOnly = list[i].http_only;
        cookies.append(WTF::move(cookie));
    }
    if (cookies.isEmpty())
        return;
    WebSixCoreThread::post([cookies = WTF::move(cookies)] {
        // the store needs the rest of the engine, which starts with the first page
        if (!store_usable) {
            waitingCookies().appendVector(cookies);
            return;
        }
        WebSixCookies::current().cookieDatabase().setCookies(cookies);
    });
}

void WebSixCookies::start()
{
    store_usable = true;
    if (auto cookies = std::exchange(waitingCookies(), { }); !cookies.isEmpty())
        current().cookieDatabase().setCookies(cookies);
}
