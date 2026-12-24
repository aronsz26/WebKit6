#import "YZApps.h"
#import "YZWebClip.h"
#import <objc/runtime.h>
#include "yozora_core.h"
#undef standardUserDefaults
#undef mainBundle

static IMP YZHook(NSString *owner, NSString *message, IMP replacement) {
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

static YZAppsPage *YZActive(UIWebView *web) {
    YZAppsPage *page = [YZAppsPage pageOfWebView:web];
    return page.active ? page : nil;
}

static void (*old_loadRequest)(id, SEL, NSURLRequest *);
void YZAppsSystemLoad(UIWebView *web, NSURLRequest *request) { old_loadRequest(web, @selector(loadRequest:), request); }
static BOOL YZLoad(UIWebView *web, NSURLRequest *request) {
    YZAppsPage *page = [YZAppsPage handlesURL:[request URL]] && ![request HTTPBodyStream] ? [YZAppsPage takeOver:web] : nil;
    [page loadRequest:request];
    return page != nil;
}
static void new_loadRequest(UIWebView *self, SEL _cmd, NSURLRequest *request) {
    if (YZLoad(self, request))
        return;
    [YZActive(self) leave];
    old_loadRequest(self, _cmd, request);
}
@interface NSObject (YZAppsSheet)
- (UIWebView *)webView;
@end

// the window for the login of a hotspot loads past the calls of its web view
static void (*old_sheetLoad)(id, SEL, NSURLRequest *, id);
static void new_sheetLoad(id self, SEL _cmd, NSURLRequest *request, id frame) {
    if (!YZLoad([self webView], request))
        old_sheetLoad(self, _cmd, request, frame);
}
static void (*old_sheetInterface)(id, SEL, NSString *);
static void new_sheetInterface(id self, SEL _cmd, NSString *name) {
    old_sheetInterface(self, _cmd, name);
    yozora_set_interface([name UTF8String]);
}

static void (*old_loadHTML)(id, SEL, NSString *, NSURL *);
static void new_loadHTML(UIWebView *self, SEL _cmd, NSString *html, NSURL *base) {
    YZAppsPage *page = [html length] && [YZAppsPage handlesURL:base] ? [YZAppsPage takeOver:self] : nil;
    if (page) {
        [page loadHTML:html address:base];
        return;
    }
    [YZActive(self) leave];
    old_loadHTML(self, _cmd, html, base);
}

static void (*old_loadData)(id, SEL, NSData *, NSString *, NSString *, NSURL *);
static void new_loadData(UIWebView *self, SEL _cmd, NSData *data, NSString *type, NSString *encoding, NSURL *base) {
    NSString *html = nil;
    if ([type hasPrefix:@"text/html"] && [YZAppsPage handlesURL:base]) {
        CFStringEncoding known = [encoding length] ? CFStringConvertIANACharSetNameToEncoding((CFStringRef)encoding) : kCFStringEncodingUTF8;
        html = [[[NSString alloc] initWithData:data encoding:known == kCFStringEncodingInvalidId ? NSUTF8StringEncoding : CFStringConvertEncodingToNSStringEncoding(known)] autorelease];
    }
    YZAppsPage *page = [html length] ? [YZAppsPage takeOver:self] : nil;
    if (page) {
        [page loadHTML:html address:base];
        return;
    }
    [YZActive(self) leave];
    old_loadData(self, _cmd, data, type, encoding, base);
}

static void (*old_reload)(id, SEL);
static void new_reload(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    page ? [page reload] : old_reload(self, _cmd);
}
static void (*old_stop)(id, SEL);
static void new_stop(UIWebView *self, SEL _cmd) {
    [YZActive(self) stop];
    old_stop(self, _cmd);
}
static void (*old_goBack)(id, SEL);
static void new_goBack(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    page ? [page go:-1] : old_goBack(self, _cmd);
}
static void (*old_goForward)(id, SEL);
static void new_goForward(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    page ? [page go:1] : old_goForward(self, _cmd);
}
static BOOL (*old_canGoBack)(id, SEL);
static BOOL new_canGoBack(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    return page ? [page canGo:-1] : old_canGoBack(self, _cmd);
}
static BOOL (*old_canGoForward)(id, SEL);
static BOOL new_canGoForward(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    return page ? [page canGo:1] : old_canGoForward(self, _cmd);
}
static BOOL (*old_isLoading)(id, SEL);
static BOOL new_isLoading(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    return page ? page.loading : old_isLoading(self, _cmd);
}
static NSURLRequest *(*old_request)(id, SEL);
static NSURLRequest *new_request(UIWebView *self, SEL _cmd) {
    YZAppsPage *page = YZActive(self);
    return page ? [page request] : old_request(self, _cmd);
}
static NSString *(*old_evaluate)(id, SEL, NSString *);
static NSString *new_evaluate(UIWebView *self, SEL _cmd, NSString *script) {
    YZAppsPage *page = YZActive(self);
    return page ? [page evaluate:script] : old_evaluate(self, _cmd, script);
}
static void (*old_dealloc)(id, SEL);
static void new_dealloc(UIWebView *self, SEL _cmd) {
    [YZAppsPage webViewGoes:self];
    old_dealloc(self, _cmd);
}
// under a finger the empty view of the system puts its own height here, the page then bounces back to its top
static void (*old_contentSize)(id, SEL, CGSize);
static void new_contentSize(UIScrollView *self, SEL _cmd, CGSize size) {
    UIView *web = self.superview;
    YZAppsPage *page = [web isKindOfClass:[UIWebView class]] ? YZActive((UIWebView *)web) : nil;
    if (!page || page.sizing)
        old_contentSize(self, _cmd, size);
}
// settings, privacy, browsing: clear third party cookies
static void (*old_cookiesCleared)(id, SEL);
static void new_cookiesCleared(id self, SEL _cmd) {
    [YZAppsPage clearSiteData];
    old_cookiesCleared(self, _cmd);
}

// some apps name themselves to their pages. what they add goes behind our own name
void YZAppsTakeUserAgent(void) {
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
        agent = [[NSString stringWithUTF8String:yozora_user_agent()] stringByAppendingString:own];
    }
    yozora_set_user_agent([agent UTF8String]);
}

@implementation NSBundle (YZApps)
+ (NSBundle *)yz_appBundle { return [NSBundle mainBundle]; }
@end

@interface YZAppsWatcher : NSObject
@end
@implementation YZAppsWatcher
+ (void)memory { [YZAppsPage releaseMemory]; }
+ (void)background { [YZAppsPage enterBackground]; }
+ (void)foreground { [YZAppsPage leaveBackground]; }
@end

#define YZTake(name, message) old_##name = (__typeof__(old_##name))YZHook(@"UIWebView", @message, (IMP)new_##name)

static yozora_core *YZCoreOfView(id view) { return [YZAppsPage coreOfDocumentView:view]; }

// folder is where the pages of this app keep their things
__attribute__((visibility("default"))) void webkit6_apps_start(const char *folder) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    YZUseFolder([NSString stringWithUTF8String:folder]);
    yozora_initialize_javascript();
    YZTake(loadRequest, "loadRequest:");
    YZTake(loadHTML, "loadHTMLString:baseURL:");
    YZTake(loadData, "loadData:MIMEType:textEncodingName:baseURL:");
    YZTake(reload, "reload");
    YZTake(stop, "stopLoading");
    YZTake(goBack, "goBack");
    YZTake(goForward, "goForward");
    YZTake(canGoBack, "canGoBack");
    YZTake(canGoForward, "canGoForward");
    YZTake(isLoading, "isLoading");
    YZTake(request, "request");
    YZTake(evaluate, "stringByEvaluatingJavaScriptFromString:");
    YZTake(dealloc, "dealloc");
    old_contentSize = (__typeof__(old_contentSize))YZHook(@"_UIWebViewScrollView", @"setContentSize:", (IMP)new_contentSize);
    if (NSClassFromString(@"WebSheetView")) {
        old_sheetLoad = (__typeof__(old_sheetLoad))YZHook(@"WebSheetView", @"_loadRequest:inFrame:", (IMP)new_sheetLoad);
        old_sheetInterface = (__typeof__(old_sheetInterface))YZHook(@"WebSheetView", @"setInterfaceName:", (IMP)new_sheetInterface);
    }
    if (NSClassFromString(@"WebAppController"))
        YZWebClipStart(YZCoreOfView, NO);
    if (NSClassFromString(@"GMOSearchDomainManager"))
        old_cookiesCleared = (__typeof__(old_cookiesCleared))YZHook(@"GMOSearchDomainManager", @"cookiesCleared", (IMP)new_cookiesCleared);
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:[YZAppsWatcher class] selector:@selector(memory) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    [center addObserver:[YZAppsWatcher class] selector:@selector(background) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [center addObserver:[YZAppsWatcher class] selector:@selector(foreground) name:UIApplicationWillEnterForegroundNotification object:nil];
    [pool drain];
}
