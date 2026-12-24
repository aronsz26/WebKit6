#ifndef YOZORA_SYSTEM_PROXY_H
#define YOZORA_SYSTEM_PROXY_H

#include <CoreFoundation/CFNumber.h>
#include <CFNetwork/CFProxySupport.h>
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
#include <netinet/in.h>
#include <sys/socket.h>

#ifndef IP_BOUND_IF
#define IP_BOUND_IF 25
#endif
#ifndef IPV6_BOUND_IF
#define IPV6_BOUND_IF 125
#endif

#ifdef __cplusplus
extern "C"
#else
extern
#endif
unsigned yozora_bound_interface(void);

/* the login of a hotspot is only there over wi-fi, the system goes over the mobile network until it is done */
static int yozora_bind_socket(void *context, curl_socket_t handle, curlsocktype purpose)
{
    unsigned index = yozora_bound_interface();
    (void)context;
    (void)purpose;
    if (index && setsockopt(handle, IPPROTO_IP, IP_BOUND_IF, &index, sizeof index))
        setsockopt(handle, IPPROTO_IPV6, IPV6_BOUND_IF, &index, sizeof index);
    return CURL_SOCKOPT_OK;
}

static inline void yozora_apply_proxy_settings(CURL *handle, const char *address)
{
    int secure = !strncmp(address, "https://", 8);
    if (!secure && strncmp(address, "http://", 7))
        return;
    if (yozora_bound_interface())
        curl_easy_setopt(handle, CURLOPT_SOCKOPTFUNCTION, yozora_bind_socket);
    CFDictionaryRef settings = CFNetworkCopySystemProxySettings();
    if (!settings)
        return;
    CFURLRef url = CFURLCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)address,
        strlen(address), kCFStringEncodingUTF8, NULL);
    // The iOS Wi-Fi settings supply one HTTP proxy for both schemes.
    CFNumberRef manual = (CFNumberRef)CFDictionaryGetValue(settings, kCFNetworkProxiesHTTPEnable);
    int manual_enabled = 0;
    if (secure && url && manual && CFNumberGetValue(manual, kCFNumberIntType, &manual_enabled) && manual_enabled) {
        CFMutableStringRef lookup = CFStringCreateMutableCopy(kCFAllocatorDefault, 0, CFURLGetString(url));
        if (lookup) {
            CFStringDelete(lookup, CFRangeMake(4, 1));
            CFURLRef http_url = CFURLCreateWithString(kCFAllocatorDefault, lookup, NULL);
            CFRelease(lookup);
            if (http_url) {
                CFRelease(url);
                url = http_url;
            }
        }
    }
    CFArrayRef proxies = url ? CFNetworkCopyProxiesForURL(url, settings) : NULL;
    if (url)
        CFRelease(url);
    CFRelease(settings);
    if (!proxies)
        return;

    if (CFArrayGetCount(proxies)) {
        CFDictionaryRef proxy = (CFDictionaryRef)CFArrayGetValueAtIndex(proxies, 0);
        CFStringRef type = (CFStringRef)CFDictionaryGetValue(proxy, kCFProxyTypeKey);
        if (type && CFEqual(type, kCFProxyTypeNone)) {
            curl_easy_setopt(handle, CURLOPT_PROXY, "");
        } else if (type && (CFEqual(type, kCFProxyTypeHTTP) || CFEqual(type, kCFProxyTypeHTTPS))) {
            CFStringRef host = (CFStringRef)CFDictionaryGetValue(proxy, kCFProxyHostNameKey);
            CFNumberRef port = (CFNumberRef)CFDictionaryGetValue(proxy, kCFProxyPortNumberKey);
            char name[256];
            int number = 0;
            if (host && port && CFNumberGetValue(port, kCFNumberIntType, &number)
                && number > 0 && number <= 65535
                && CFStringGetCString(host, name, sizeof name, kCFStringEncodingASCII)
                && name[0] && !strpbrk(name, "/@?# \t\r\n")) {
                char endpoint[sizeof name + 2];
                if (strchr(name, ':') && name[0] != '[')
                    snprintf(endpoint, sizeof endpoint, "[%s]", name);
                else
                    snprintf(endpoint, sizeof endpoint, "%s", name);
                // The proxy for HTTPS destinations uses the same HTTP transport and CONNECT.
                curl_easy_setopt(handle, CURLOPT_PROXYTYPE, (long)CURLPROXY_HTTP);
                curl_easy_setopt(handle, CURLOPT_PROXYPORT, (long)number);
                curl_easy_setopt(handle, CURLOPT_PROXY, endpoint);
                curl_easy_setopt(handle, CURLOPT_NOPROXY, "");
            }
        }
    }
    CFRelease(proxies);
}

/* the system leaves autoreleased objects behind, and the threads that ask have no pool */
#ifdef __cplusplus
extern "C" {
#endif
void *objc_autoreleasePoolPush(void);
void objc_autoreleasePoolPop(void *pool);
#ifdef __cplusplus
}
#endif

static inline void yozora_apply_system_proxy(CURL *handle, const char *address)
{
    void *pool = objc_autoreleasePoolPush();
    yozora_apply_proxy_settings(handle, address);
    objc_autoreleasePoolPop(pool);
}

#endif
