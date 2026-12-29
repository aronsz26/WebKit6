#pragma once

#include <string>
#include <wtf/URL.h>
#include <wtf/text/WTFString.h>

namespace WebCore {
class ResourceRequest;
class CurlResponse;
class NetworkStorageSession;
struct Cookie;
}

namespace WebSixCookies {

// the cookie store of the profile, shared by every tab, created on first use on the core thread
WebCore::NetworkStorageSession& session();
// the store a request uses: the profile, or while the private session runs a store in memory that clearPrivate empties
WebCore::NetworkStorageSession& current();
// the Cookie header value for a request, empty when the page forbids cookies or none match
// `expected` is the store the load began with: when another session is on by now it gets nothing of that one
String requestHeader(const WebCore::ResourceRequest&, WebCore::NetworkStorageSession* expected = nullptr);
// the Cookie header the store of the moment would send to url as its own first party: HttpOnly and Secure cookies included, empty when none match
String headerForURL(const URL&);
// keeps the Set-Cookie lines of a response, a redirect hop included
// the store is the one of the time the request began: an answer that comes after private browsing was switched is not kept
void receive(const WebCore::ResourceRequest&, const WebCore::CurlResponse&, WebCore::NetworkStorageSession&);
// core thread only: what an app keeps outside is put in, and what a site sets for url is told to the app
void put(const WebCore::Cookie&);
void tellObserver(const URL&);
// once the engine is up: takes in what an app gave before
void start();
// the database file, read when the store is first used
void setStorePath(const std::string&);
// forgets every cookie of the profile
void clear();
// forgets the cookies of the private session
void clearPrivate();
// core thread only: refuses the cookies of other sites than the page's unless they already have some
void setThirdPartyBlocked(bool);

}
