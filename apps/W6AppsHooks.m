#import "W6Apps.h"
#import "W6WebClip.h"
#import <objc/runtime.h>
#include "websix_core.h"
#undef standardUserDefaults
#undef mainBundle

static IMP W6Hook(NSString *owner, NSString *message, IMP replacement) {
    Class type = NSClassFromString(owner);
    Method method = type ? class_getInstanceMethod(type, NSSelectorFromString(message)) : NULL;
    if (!method) {
        NSLog(@"webkit6: no %@ %@", owner, message);
        return NULL;
    }
    IMP old = method_getImplementation(method);
    // an inherited method gets its own entry, the class above stays as it is
    if (!class_addMethod(type, method_getName(method), replacement, method_getTypeEncoding(method)))
        method_setImplementation(method, replacement);
    return old;
}

static W6AppsPage *W6Active(UIWebView *web) {
    W6AppsPage *page = [W6AppsPage pageOfWebView:web];
    return page.active ? page : nil;
}

static void (*old_loadRequest)(id, SEL, NSURLRequest *);
void W6AppsSystemLoad(UIWebView *web, NSURLRequest *request) { old_loadRequest(web, @selector(loadRequest:), request); }
static BOOL W6Load(UIWebView *web, NSURLRequest *request) {
    if (![W6AppsPage handlesURL:[request URL]] || [request HTTPBodyStream] || ![request HTTPShouldHandleCookies] ||
        [request valueForHTTPHeaderField:@"Cookie"])
        return NO;
    W6AppsPage *page = [W6AppsPage takeOver:web];
    [page loadRequest:request];
    return page != nil;
}
static void new_loadRequest(UIWebView *self, SEL _cmd, NSURLRequest *request) {
    if (W6Load(self, request))
        return;
    [W6Active(self) leave];
    old_loadRequest(self, _cmd, request);
}
@interface NSObject (W6AppsSheet)
- (UIWebView *)webView;
@end

// the window for the login of a hotspot loads past the calls of its web view
static void (*old_sheetLoad)(id, SEL, NSURLRequest *, id);
static void new_sheetLoad(id self, SEL _cmd, NSURLRequest *request, id frame) {
    UIWebView *web = [self webView];
    if (W6Load(web, request))
        return;
    [W6Active(web) leave];
    old_sheetLoad(self, _cmd, request, frame);
}
static void (*old_sheetInterface)(id, SEL, NSString *);
static void new_sheetInterface(id self, SEL _cmd, NSString *name) {
    old_sheetInterface(self, _cmd, name);
    websix_set_interface([name UTF8String]);
}

static void (*old_loadHTML)(id, SEL, NSString *, NSURL *);
static void new_loadHTML(UIWebView *self, SEL _cmd, NSString *html, NSURL *base) {
    W6AppsPage *page = [html length] && [W6AppsPage handlesURL:base] ? [W6AppsPage takeOver:self] : nil;
    if (page) {
        [page loadHTML:html address:base];
        return;
    }
    [W6Active(self) leave];
    old_loadHTML(self, _cmd, html, base);
}

static void (*old_loadData)(id, SEL, NSData *, NSString *, NSString *, NSURL *);
static void new_loadData(UIWebView *self, SEL _cmd, NSData *data, NSString *type, NSString *encoding, NSURL *base) {
    NSString *html = nil;
    NSString *mime = [[[type componentsSeparatedByString:@";"] objectAtIndex:0] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([data length] && [mime length] && [mime caseInsensitiveCompare:@"text/html"] == NSOrderedSame && [W6AppsPage handlesURL:base]) {
        CFStringEncoding known = [encoding length] ? CFStringConvertIANACharSetNameToEncoding((CFStringRef)encoding) : kCFStringEncodingUTF8;
        if (known != kCFStringEncodingInvalidId)
            html = [[[NSString alloc] initWithData:data encoding:CFStringConvertEncodingToNSStringEncoding(known)] autorelease];
    }
    W6AppsPage *page = [html length] ? [W6AppsPage takeOver:self] : nil;
    if (page) {
        [page loadHTML:html address:base];
        return;
    }
    [W6Active(self) leave];
    old_loadData(self, _cmd, data, type, encoding, base);
}

static void (*old_reload)(id, SEL);
static void new_reload(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    page ? [page reload] : old_reload(self, _cmd);
}
static void (*old_stop)(id, SEL);
static void new_stop(UIWebView *self, SEL _cmd) {
    [W6Active(self) stop];
    old_stop(self, _cmd);
}
static void (*old_goBack)(id, SEL);
static void new_goBack(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    page ? [page go:-1] : old_goBack(self, _cmd);
}
static void (*old_goForward)(id, SEL);
static void new_goForward(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    page ? [page go:1] : old_goForward(self, _cmd);
}
static BOOL (*old_canGoBack)(id, SEL);
static BOOL new_canGoBack(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    return page ? [page canGo:-1] : old_canGoBack(self, _cmd);
}
static BOOL (*old_canGoForward)(id, SEL);
static BOOL new_canGoForward(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    return page ? [page canGo:1] : old_canGoForward(self, _cmd);
}
static BOOL (*old_isLoading)(id, SEL);
static BOOL new_isLoading(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    return page ? page.loading : old_isLoading(self, _cmd);
}
static NSURLRequest *(*old_request)(id, SEL);
static NSURLRequest *new_request(UIWebView *self, SEL _cmd) {
    W6AppsPage *page = W6Active(self);
    return page ? [page request] : old_request(self, _cmd);
}
static NSString *(*old_evaluate)(id, SEL, NSString *);
static NSString *new_evaluate(UIWebView *self, SEL _cmd, NSString *script) {
    W6AppsPage *page = W6Active(self);
    return page ? [page evaluate:script] : old_evaluate(self, _cmd, script);
}
static void (*old_dealloc)(id, SEL);
static void new_dealloc(UIWebView *self, SEL _cmd) {
    [W6AppsPage webViewGoes:self];
    old_dealloc(self, _cmd);
}
// under a finger the empty view of the system puts its own height here, the page then bounces back to its top
static void (*old_contentSize)(id, SEL, CGSize);
static void new_contentSize(UIScrollView *self, SEL _cmd, CGSize size) {
    UIView *web = self.superview;
    W6AppsPage *page = [web isKindOfClass:[UIWebView class]] ? W6Active((UIWebView *)web) : nil;
    if (!page || page.sizing)
        old_contentSize(self, _cmd, size);
}
// settings, privacy, browsing: clear third party cookies
static void (*old_cookiesCleared)(id, SEL);
static void new_cookiesCleared(id self, SEL _cmd) {
    [W6AppsPage clearSiteData];
    old_cookiesCleared(self, _cmd);
}

// some apps name themselves to their pages. what they add goes behind our own name
void W6AppsTakeUserAgent(void) {
    NSString *agent = [[NSUserDefaults standardUserDefaults] stringForKey:@"UserAgent"];
    if (![agent length])
        agent = [[NSUserDefaults standardUserDefaults] stringForKey:@"User-Agent"];
    if (![agent length])
        return;
    NSRange mobile = [agent rangeOfString:@" Mobile/"];
    if ([agent hasPrefix:@"Mozilla/5.0 (iP"] && mobile.length) {
        NSRange rest = NSMakeRange(NSMaxRange(mobile), [agent length] - NSMaxRange(mobile));
        NSRange space = [agent rangeOfString:@" " options:0 range:rest];
        if (!space.length)
            return;
        NSString *own = [[agent substringFromIndex:space.location] stringByReplacingOccurrencesOfString:@" Safari/8536.25" withString:@""];
        agent = [[NSString stringWithUTF8String:websix_user_agent()] stringByAppendingString:own];
    }
    websix_set_user_agent([agent UTF8String]);
}

@implementation NSBundle (W6Apps)
+ (NSBundle *)w6_appBundle { return [NSBundle mainBundle]; }
@end

@interface W6AppsWatcher : NSObject
@end
@implementation W6AppsWatcher
+ (void)memory:(NSNotification *)notification { [W6AppsPage releaseMemory]; }
+ (void)background:(NSNotification *)notification { [W6AppsPage enterBackground]; }
+ (void)foreground:(NSNotification *)notification { [W6AppsPage leaveBackground]; }
@end

#define W6Take(name, message) old_##name = (__typeof__(old_##name))W6Hook(@"UIWebView", @message, (IMP)new_##name)

static websix_core *W6CoreOfView(id view) { return [W6AppsPage coreOfDocumentView:view]; }

// folder is where the pages of this app keep their things
__attribute__((visibility("default"))) void webkit6_apps_start(const char *folder) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    W6UseFolder([NSString stringWithUTF8String:folder]);
    websix_initialize_javascript();
    W6Take(loadRequest, "loadRequest:");
    W6Take(loadHTML, "loadHTMLString:baseURL:");
    W6Take(loadData, "loadData:MIMEType:textEncodingName:baseURL:");
    W6Take(reload, "reload");
    W6Take(stop, "stopLoading");
    W6Take(goBack, "goBack");
    W6Take(goForward, "goForward");
    W6Take(canGoBack, "canGoBack");
    W6Take(canGoForward, "canGoForward");
    W6Take(isLoading, "isLoading");
    W6Take(request, "request");
    W6Take(evaluate, "stringByEvaluatingJavaScriptFromString:");
    W6Take(dealloc, "dealloc");
    old_contentSize = (__typeof__(old_contentSize))W6Hook(@"_UIWebViewScrollView", @"setContentSize:", (IMP)new_contentSize);
    if (NSClassFromString(@"WebSheetView")) {
        old_sheetLoad = (__typeof__(old_sheetLoad))W6Hook(@"WebSheetView", @"_loadRequest:inFrame:", (IMP)new_sheetLoad);
        old_sheetInterface = (__typeof__(old_sheetInterface))W6Hook(@"WebSheetView", @"setInterfaceName:", (IMP)new_sheetInterface);
    }
    if (NSClassFromString(@"WebAppController"))
        W6WebClipStart(W6CoreOfView, NO);
    if (NSClassFromString(@"GMOSearchDomainManager"))
        old_cookiesCleared = (__typeof__(old_cookiesCleared))W6Hook(@"GMOSearchDomainManager", @"cookiesCleared", (IMP)new_cookiesCleared);
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:[W6AppsWatcher class] selector:@selector(memory:) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    [center addObserver:[W6AppsWatcher class] selector:@selector(background:) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [center addObserver:[W6AppsWatcher class] selector:@selector(foreground:) name:UIApplicationWillEnterForegroundNotification object:nil];
    [pool drain];
}
