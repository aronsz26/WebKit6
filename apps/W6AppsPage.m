#import "../app/W6Compat.h"
#import "W6Apps.h"
#import "../safari/W6Safari.h"
#import "../app/W6Settings.h"
#import "../app/W6Strings.h"
#import "../app/W6SceneView.h"
#import "../app/W6Sheets.h"
#import "../app/W6MediaPlayer.h"
#import "../app/W6VideoController.h"
#import "../app/W6Location.h"
#import "../app/W6Certificates.h"
#import "websix_core.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <sys/stat.h>

#define W6SafariResources @"/private/var/lib/webkit6"

// what the app itself asks of its web views
@interface NSObject (W6AppsCalls)
- (void)setURLString:(NSString *)url;
- (void)setPageTitle:(NSString *)title;
- (void)swapWebViewForImageViewOnlyIfReady;
- (void)uiWebView:(UIWebView *)web didFirstLayoutInFrame:(id)frame;
- (id)_documentView;
- (id)progressDelegate;
- (void)webView:(UIWebView *)web progressDidChange:(float)progress;
@end

static NSString *W6Text(NSString *english) {
    static NSDictionary *german;
    static BOOL looked;
    if (!looked) {
        looked = YES;
        // the app itself speaks the language of the phone
        NSArray *languages = [NSLocale preferredLanguages];
        if ([languages count] && [[languages objectAtIndex:0] hasPrefix:@"de"])
            german = [[NSDictionary alloc] initWithObjectsAndKeys:@"Öffnen", @"Open", @"Kopieren", @"Copy", @"Bild sichern", @"Save Image", @"Abbrechen", @"Cancel",
                @"Erlauben", @"Allow", @"Nicht erlauben", @"Don’t Allow", @"Anmelden", @"Log In", @"Seite kann nicht geöffnet werden", @"Cannot Open Page",
                @"Darf diese Website deinen aktuellen Ort verwenden?", @"May this website use your current location?",
                @"Diese Seite bleibt ohne ihre großen Skripte leer. Sie brauchen viel Speicher und machen das iPhone langsam.",
                @"This page stays empty without its large scripts. They need a lot of memory and make the iPhone slow.",
                @"Keine App auf diesem iPhone öffnet diese Datei.", @"No app on this iPhone opens this file.", nil];
    }
    NSString *text = [german objectForKey:english];
    return text ? text : english;
}

enum { W6AlertAuth = 1, W6AlertPlace, W6AlertScripts, W6AlertFailure, W6AlertScript };

// the one app with a set of rules of its own
static BOOL W6IsGoogle(void) {
    static int known = -1;
    if (known < 0)
        known = NSClassFromString(@"GMOWebView") != nil;
    return known;
}

static CGRect W6KeyboardFrame;
static CFMutableArrayRef W6Pages;
static char W6PageKey;
static CADisplayLink *W6Link;

@interface W6AppsPage () <W6PageViewDelegate, W6VideoControllerDelegate, UIGestureRecognizerDelegate, UIActionSheetDelegate, UIAlertViewDelegate, UIDocumentInteractionControllerDelegate> {
    // the web view owns the page
    UIWebView *_web;
    UIScrollView *_scroll;
    UIPanGestureRecognizer *_pan;
    websix_core *_core;
    W6PageView *_view;
    BOOL _active;
    BOOL _restorePinch;
    BOOL _shown;
    void (^_pending)(void);
    BOOL _creating;
    BOOL _parked;
    BOOL _parking;
    // the memory went to someone else, the page is loaded again when it is seen and gets its history back
    BOOL _dropped;
    NSArray *_kept;
    int _keptPlace;
    CFTimeInterval _parkedAt;
    CFTimeInterval _lastScene;
    CGSize _coreSize;
    float _coreRaster;
    int _held; // window.orientation of the page + 1, 0 before the first size
    int _restoreScroll;
    // the core loads a page again on the way back, so the rows it was left at are kept here, by place in the history
    NSMutableDictionary *_rows;
    int _place;
    int _goingTo;
    BOOL _committed;
    BOOL _systemOnly;
    unsigned _navigations;
    // one page has come
    BOOL _arrived;
    // the first row of the page and where the core was sent last
    int _top;
    int _coreY;
    BOOL _syncing;
    BOOL _innerPan;
    // what the delegate was told
    BOOL _loading;
    BOOL _stopping;
    float _progress;
    int _state;
    unsigned _loads;
    // the address the delegate has agreed to already
    NSString *_agreed;
    NSString *_url;
    NSString *_title;
    // some searches go out under another address, the app keeps the one it asked for and marks its tab by it
    NSString *_asked;
    NSString *_askedURL;
    unsigned _historySerial;
    // the app wiped the page, the old picture does not come back
    BOOL _wiped;
    BOOL _reportedEmpty;
    websix_core *_window;
    CFTimeInterval _windowTime;
    UIAlertView *_alert;
    int _alertKind;
    unsigned _alertID;
    UIActionSheet *_sheet;
    NSString *_sheetLink;
    NSString *_sheetImage;
    W6Sheet *_control;
    W6FilePicker *_picker;
    NSMutableDictionary *_players;
    W6VideoController *_video;
    unsigned _leavingVideo;
    W6Location *_location;
    NSMutableSet *_photos;
    UIDocumentInteractionController *_opener;
}
- (id)initWithWebView:(UIWebView *)web;
- (void)detach;
- (void)pumpAtTime:(CFTimeInterval)time;
- (BOOL)busy;
- (void)drop;
- (void)tellSheet:(BOOL)title;
- (void)destroyCore;
- (void)dropWindow;
- (void)layout;
- (void)followScroll;
- (void)placeScroll;
- (void)followState;
- (void)finishWithError:(NSError *)error;
- (void)askKind:(int)kind title:(NSString *)title message:(NSString *)message confirm:(NSString *)confirm;
- (void)tell:(NSString *)message;
- (void)watchQuestions;
- (void)watchControls;
- (void)watchDownloads;
- (void)openFile:(NSString *)path;
- (void)offerHit:(const websix_hit *)hit;
- (void)handleMedia:(const websix_media_request *)request;
- (void)dismissVideoAnimated:(BOOL)animated;
@end

@interface W6AppsLink : NSObject
+ (void)fire:(CADisplayLink *)link;
+ (void)keyboardShown:(NSNotification *)note;
+ (void)keyboardHidden:(NSNotification *)note;
@end

static NSArray *W6AllPages(void) {
    NSMutableArray *pages = [NSMutableArray array];
    for (CFIndex i = 0; W6Pages && i < CFArrayGetCount(W6Pages); ++i)
        [pages addObject:(id)CFArrayGetValueAtIndex(W6Pages, i)];
    return pages;
}

@implementation W6AppsLink
+ (void)fire:(CADisplayLink *)link {
    static CFTimeInterval lastBusy, watched;
    BOOL busy = NO;
    NSArray *pages = W6AllPages();
    // what the page before left behind goes a little after the change
    if ([pages count] && link.timestamp - watched > 1) {
        watched = link.timestamp;
        if (websix_watch_memory())
            [W6AppsPage releaseMemory];
    }
    for (W6AppsPage *page in pages) {
        [page pumpAtTime:link.timestamp];
        busy = busy || [page busy];
    }
    if (busy)
        lastBusy = link.timestamp;
    // a page that rests is looked at less often, a finger ends that at once. an app without a page has nothing to look at
    NSInteger interval = busy ? 1 : ![pages count] ? 15 : link.timestamp - lastBusy < 1 ? 2 : 4;
    if (link.frameInterval != interval)
        link.frameInterval = interval;
}
+ (void)keyboardShown:(NSNotification *)note { W6KeyboardFrame = [[[note userInfo] objectForKey:UIKeyboardFrameEndUserInfoKey] CGRectValue]; }
+ (void)keyboardHidden:(NSNotification *)note {
    (void)note;
    W6KeyboardFrame = CGRectZero;
}
@end

static BOOL W6EnsureFolder(NSString *path) {
    NSDictionary *mode = [NSDictionary dictionaryWithObject:[NSNumber numberWithUnsignedShort:0700] forKey:NSFilePosixPermissions];
    NSError *error = nil;
    if ([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:mode error:&error])
        return YES;
    NSLog(@"webkit6: no folder %@: %@", path, error);
    return NO;
}

static NSError *W6Error(int code, NSString *url, NSString *text) {
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    if (url)
        [info setObject:url forKey:NSURLErrorFailingURLStringErrorKey];
    if (url && [NSURL URLWithString:url])
        [info setObject:[NSURL URLWithString:url] forKey:NSURLErrorFailingURLErrorKey];
    if ([text length])
        [info setObject:text forKey:NSLocalizedDescriptionKey];
    return [NSError errorWithDomain:NSURLErrorDomain code:code userInfo:info];
}

#pragma mark cookies

// an app signs in by its own requests and shows a page then, or reads what the page got. both see one set of cookies
static void W6GiveCookies(NSArray *cookies) {
    NSUInteger count = [cookies count];
    if (!count)
        return;
    websix_cookie *list = calloc(count, sizeof *list);
    if (!list)
        return;
    int used = 0;
    for (NSHTTPCookie *cookie in cookies) {
        websix_cookie *entry = &list[used];
        entry->name = [[cookie name] UTF8String];
        entry->value = [[cookie value] UTF8String];
        entry->domain = [[cookie domain] UTF8String];
        entry->path = [[cookie path] UTF8String];
        entry->expires = [cookie expiresDate] && ![cookie isSessionOnly] ? [[cookie expiresDate] timeIntervalSince1970] : 0;
        entry->secure = [cookie isSecure];
        entry->http_only = [cookie isHTTPOnly];
        if (entry->name && entry->value && entry->domain)
            ++used;
    }
    websix_cookies_put(list, used);
    free(list);
}

static void W6CookiesCame(const websix_cookie *list, int count) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSHTTPCookieStorage *storage = [NSHTTPCookieStorage sharedHTTPCookieStorage];
    for (int i = 0; i < count; ++i) {
        NSString *name = [NSString stringWithUTF8String:list[i].name], *value = [NSString stringWithUTF8String:list[i].value];
        NSString *domain = [NSString stringWithUTF8String:list[i].domain], *path = [NSString stringWithUTF8String:list[i].path];
        if (!name || !value || !domain)
            continue;
        NSMutableDictionary *values = [NSMutableDictionary dictionaryWithObjectsAndKeys:name, NSHTTPCookieName, value, NSHTTPCookieValue, domain, NSHTTPCookieDomain,
                                       [path length] ? path : @"/", NSHTTPCookiePath, nil];
        if (list[i].expires > 0)
            [values setObject:[NSDate dateWithTimeIntervalSince1970:list[i].expires] forKey:NSHTTPCookieExpires];
        if (list[i].secure)
            [values setObject:@"TRUE" forKey:NSHTTPCookieSecure];
        if (list[i].http_only)
            [values setObject:@"TRUE" forKey:@"HttpOnly"];
        NSHTTPCookie *cookie = [NSHTTPCookie cookieWithProperties:values];
        if (cookie)
            [storage setCookie:cookie];
    }
    [pool drain];
}

@implementation W6AppsPage
@synthesize active = _active;
@synthesize loading = _loading;
@synthesize sizing = _syncing;

+ (BOOL)handlesURL:(NSURL *)url {
    return W6SafariHandlesURL(url);
}

+ (void)start {
    static BOOL started;
    if (started)
        return;
    started = YES;
    websix_dialogs_enable(1);
    char error[256] = { 0 };
    if (W6EnsureFolder(W6SafariData) && !websix_set_site_data([W6SafariData fileSystemRepresentation], error, sizeof error))
        NSLog(@"webkit6: cookies are kept in memory only: %s", error);
    // the system may empty this folder when it needs room
    // an app of the store has a Library of its own, those of the system share one
    NSString *parent = [W6SafariData stringByDeletingLastPathComponent], *name = [W6SafariData lastPathComponent];
    BOOL alone = [[parent lastPathComponent] isEqualToString:@"Library"];
    NSString *caches = [[(alone ? parent : [parent stringByDeletingLastPathComponent]) stringByAppendingPathComponent:@"Caches"] stringByAppendingPathComponent:alone ? name : [@"WebKit6/" stringByAppendingString:name]];
    NSString *pages = [caches stringByAppendingPathComponent:@"Pages"], *scripts = [caches stringByAppendingPathComponent:@"Scripts"];
    if (W6EnsureFolder(pages) && !websix_set_http_cache([pages fileSystemRepresentation], 48 * 1024 * 1024, error, sizeof error))
        NSLog(@"webkit6: no page cache: %s", error);
    if (W6EnsureFolder(scripts) && !websix_set_bytecode_cache([scripts fileSystemRepresentation], 48 * 1024 * 1024, error, sizeof error))
        NSLog(@"webkit6: no script cache: %s", error);
    NSString *files = [W6SafariData stringByAppendingPathComponent:@"Downloads"];
    [[NSFileManager defaultManager] removeItemAtPath:files error:NULL];
    websix_downloads_set_directory([files fileSystemRepresentation]);
    [W6Settings applyToCore];
    W6AppsTakeUserAgent();
    websix_cookies_set_observer(W6CookiesCame);
    W6GiveCookies([[NSHTTPCookieStorage sharedHTTPCookieStorage] cookies]);
    CGSize glass = [[UIScreen mainScreen] bounds].size;
    websix_set_screen_size((unsigned)MIN(glass.width, glass.height), (unsigned)MAX(glass.width, glass.height));
    websix_set_standalone([[[NSBundle w6_appBundle] bundleIdentifier] isEqualToString:@"com.apple.webapp"]);
    // the picture viewer, the cookie question and the translator are each one large script
    // not all of google.com: news takes a minute and then all the memory
    static const char *const large[] = { "www.google.com", "www.google.at", "consent.google.com", "consent.google.at", "translate.google.com", "translate.google.at" };
    for (size_t i = 0; W6IsGoogle() && i < sizeof large / sizeof large[0]; ++i)
        websix_large_scripts_set_site(large[i], 1);
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:[W6AppsLink class] selector:@selector(keyboardShown:) name:UIKeyboardWillShowNotification object:nil];
    [center addObserver:[W6AppsLink class] selector:@selector(keyboardHidden:) name:UIKeyboardWillHideNotification object:nil];
    W6Link = [[CADisplayLink displayLinkWithTarget:[W6AppsLink class] selector:@selector(fire:)] retain];
    [W6Link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

+ (W6AppsPage *)pageOfWebView:(UIWebView *)web { return web ? objc_getAssociatedObject(web, &W6PageKey) : nil; }

+ (BOOL)mayTake:(UIWebView *)web {
    if (!W6IsGoogle()) {
        // counters and ads load in views nobody sees. one without a size gets it later
        CGSize size = web.bounds.size;
        return CGSizeEqualToSize(size, CGSizeZero) || (size.width >= 100 && size.height >= 80);
    }
    // the pages of the google app and the ones its settings open. google refuses a sign-in here, so the views for that stay as they are
    if ([web isKindOfClass:NSClassFromString(@"GMOWebView")])
        return YES;
    Class settings = NSClassFromString(@"GOOWebViewController");
    return settings && [web.delegate isKindOfClass:settings];
}

+ (W6AppsPage *)takeOver:(UIWebView *)web {
    W6AppsPage *page = [self pageOfWebView:web];
    if (page && page->_systemOnly)
        return nil;
    if (page || !web || ![self mayTake:web])
        return page;
    [self start];
    page = [[W6AppsPage alloc] initWithWebView:web];
    objc_setAssociatedObject(web, &W6PageKey, page, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [page release];
    return page;
}

+ (void)webViewGoes:(UIWebView *)web {
    W6AppsPage *page = [self pageOfWebView:web];
    if (!page)
        return;
    [page detach];
    objc_setAssociatedObject(web, &W6PageKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

+ (websix_core *)coreOfDocumentView:(id)view {
    for (W6AppsPage *page in W6AllPages()) {
        if (page->_active && [page->_web respondsToSelector:@selector(_documentView)] && [(id)page->_web _documentView] == view)
            return page->_core;
    }
    return NULL;
}

+ (void)releaseMemory {
    for (W6AppsPage *page in W6AllPages()) {
        if (!page->_shown)
            [page drop];
    }
    if (W6Link)
        websix_release_memory_async();
}

+ (void)clearSiteData {
    if (!W6Link)
        return;
    websix_clear_site_data();
    websix_clear_http_cache();
}

+ (void)enterBackground {
    if (!W6Link)
        return;
    W6Link.paused = YES;
    websix_set_background(1);
    UIApplication *application = [UIApplication sharedApplication];
    __block UIBackgroundTaskIdentifier task = UIBackgroundTaskInvalid;
    void (^finish)(void) = [[^{
        if (task != UIBackgroundTaskInvalid) {
            UIBackgroundTaskIdentifier ended = task;
            task = UIBackgroundTaskInvalid;
            [application endBackgroundTask:ended];
        }
    } copy] autorelease];
    task = [application beginBackgroundTaskWithExpirationHandler:finish];
    // the flushes wait for the core thread, which may sit in a script
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        websix_flush_http_cache();
        websix_flush_bytecode_cache();
        websix_flush_site_data();
        dispatch_async(dispatch_get_main_queue(), finish);
    });
}

+ (void)leaveBackground {
    if (!W6Link)
        return;
    websix_set_background(0);
    W6Link.paused = NO;
}

- (id)initWithWebView:(UIWebView *)web {
    self = [super init];
    if (!self)
        return nil;
    _web = web;
    _scroll = [web.scrollView retain];
    if (!W6Pages)
        W6Pages = CFArrayCreateMutable(NULL, 0, NULL);
    CFArrayAppendValue(W6Pages, self);
    CGSize size = _scroll.bounds.size;
    _view = [[W6PageView alloc] initWithFrame:CGRectMake(0, 0, MAX(size.width, 80), MAX(size.height, 80) + 1)];
    _view.delegate = self;
    for (UIGestureRecognizer *gesture in _view.gestureRecognizers) {
        if ([gesture isKindOfClass:[UIPanGestureRecognizer class]])
            _pan = (UIPanGestureRecognizer *)gesture;
    }
    // the page only moves what the scroll view cannot: blocks that scroll by themselves and an enlarged page
    _pan.delegate = self;
    [_scroll.panGestureRecognizer requireGestureRecognizerToFail:_pan];
    [_scroll addObserver:self forKeyPath:@"contentOffset" options:0 context:&W6PageKey];
    return self;
}

- (void)detach {
    if (!_web)
        return;
    [[self retain] autorelease];
    _loading = NO;
    [_scroll removeObserver:self forKeyPath:@"contentOffset" context:&W6PageKey];
    _active = NO;
    _web = nil;
    [self destroyCore];
    [_view removeFromSuperview];
    CFIndex index = CFArrayGetFirstIndexOfValue(W6Pages, CFRangeMake(0, CFArrayGetCount(W6Pages)), self);
    if (index != kCFNotFound)
        CFArrayRemoveValueAtIndex(W6Pages, index);
}

- (void)dealloc {
    [self detach];
    _pan.delegate = nil;
    _view.delegate = nil;
    [_view release];
    [_scroll release];
    [_agreed release];
    [_rows release];
    [_kept release];
    [_asked release];
    [_askedURL release];
    [_url release];
    [_title release];
    [_sheetLink release];
    [_sheetImage release];
    [_photos release];
    _opener.delegate = nil;
    [_opener release];
    [super dealloc];
}

#pragma mark the core

// the core thread may be busy with another page, so the core is made in the background and the work runs when it is there
- (void)withCore:(void (^)(void))work {
    if (_core) {
        work();
        return;
    }
    [_pending release];
    _pending = [work copy];
    if (_creating)
        return;
    _creating = YES;
    NSString *fonts = [W6SafariResources stringByAppendingPathComponent:@"fonts"], *roots = [W6Certificates rootsPath];
    [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_HIGH, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        char error[256] = { 0 };
        websix_core *core = websix_core_create([fonts fileSystemRepresentation], [roots fileSystemRepresentation], error, sizeof error);
        if (!core)
            NSLog(@"webkit6: no core: %s", error);
        dispatch_async(dispatch_get_main_queue(), ^{
            [self coreMade:core];
            [self release];
        });
        [pool drain];
    });
}

- (void)coreMade:(websix_core *)core {
    _creating = NO;
    void (^work)(void) = [_pending autorelease];
    _pending = nil;
    if (!core) {
        if (work && _loading)
            [self finishWithError:W6Error(NSURLErrorUnknown, _agreed, nil)];
        return;
    }
    if (!work || _core || !_web) {
        websix_core_destroy_async(core);
        return;
    }
    _core = core;
    _parked = _parking = _dropped = NO;
    _state = WEBSIX_LOAD_IDLE;
    _committed = NO;
    _historySerial = websix_core_history_serial(core);
    _navigations = websix_core_navigations(core);
    _coreSize = CGSizeZero;
    _coreY = 0;
    _view.core = core;
    websix_core_ask_navigation(core, 1);
    [self layout];
    work();
}

- (void)closeQuestions {
    websix_core_drop_dialog(_core);
    _alert.delegate = nil;
    [_alert dismissWithClickedButtonIndex:_alert.cancelButtonIndex animated:NO];
    [_alert release];
    _alert = nil;
    _sheet.delegate = nil;
    [_sheet dismissWithClickedButtonIndex:_sheet.cancelButtonIndex animated:NO];
    [_sheet release];
    _sheet = nil;
    if (_control) {
        _control.onCancel = nil;
        _control.onDone = nil;
        [_control dismissAnimated:NO];
        [_control release];
        _control = nil;
    }
    if (_picker) {
        W6FilePicker *picker = _picker;
        _picker = nil;
        [picker cancel];
        [picker release];
    }
}

- (void)destroyCore {
    [_pending release];
    _pending = nil;
    if (!_core)
        return;
    [self closeQuestions];
    [self dismissVideoAnimated:NO];
    [self dropWindow];
    [_location detachCore:_core];
    [_location release];
    _location = nil;
    [_view stopFling];
    _restoreScroll = _coreY;
    for (W6MediaPlayer *player in [_players allValues])
        [player shutDown];
    [_players release];
    _players = nil;
    [_view clearFrame];
    _view.core = NULL;
    websix_core *core = _core;
    _core = NULL;
    websix_core_destroy_async(core);
}

- (void)drop {
    if (!_core || _loading || !_url)
        return;
    _dropped = YES;
    NSArray *kept = [self historyAt:&_keptPlace];
    [_kept release];
    _kept = [kept retain];
    [self destroyCore];
}

- (void)wake {
    if (!_core || (!_parked && !_parking))
        return;
    _parked = _parking = NO;
    websix_core_unpark(_core);
}

#pragma mark the web view

- (void)activate {
    if (_active)
        return;
    _active = YES;
    _coreSize = CGSizeZero;
    [_scroll addSubview:_view];
    _restorePinch = [_scroll respondsToSelector:@selector(pinchGestureRecognizer)] && _scroll.pinchGestureRecognizer.enabled;
    if (_restorePinch)
        _scroll.pinchGestureRecognizer.enabled = NO;
}

- (void)leave {
    if (!_active)
        return;
    ++_loads;
    [self destroyCore];
    _active = _loading = _dropped = NO;
    [_view removeFromSuperview];
    [_url release];
    _url = nil;
    [_title release];
    _title = nil;
    [self setAgreed:nil];
    [_asked release];
    [_askedURL release];
    _asked = _askedURL = nil;
    [_kept release];
    _kept = nil;
    [_rows removeAllObjects];
    _restoreScroll = 0;
    _arrived = _stopping = NO;
    if (_restorePinch)
        _scroll.pinchGestureRecognizer.enabled = YES;
}

- (BOOL)askDelegate:(NSURLRequest *)request type:(UIWebViewNavigationType)type {
    id<UIWebViewDelegate> delegate = _web.delegate;
    if (![delegate respondsToSelector:@selector(webView:shouldStartLoadWithRequest:navigationType:)])
        return YES;
    return [delegate webView:_web shouldStartLoadWithRequest:request navigationType:type];
}

- (NSURLRequest *)requestForAddress:(NSString *)address {
    NSURL *url = address ? [NSURL URLWithString:address] : nil;
    if (!url)
        return nil;
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
    [request setMainDocumentURL:url];
    return request;
}

- (void)setAgreed:(NSString *)address {
    [_agreed autorelease];
    _agreed = [address copy];
}

- (void)startLoading {
    _reportedEmpty = NO;
    if (_loading)
        return;
    _stopping = NO;
    _loading = YES;
    _progress = 0;
    id<UIWebViewDelegate> delegate = _web.delegate;
    if ([delegate respondsToSelector:@selector(webViewDidStartLoad:)])
        [delegate webViewDidStartLoad:_web];
}

- (void)finishWithError:(NSError *)error {
    if (!_loading)
        return;
    _loading = _stopping = NO;
    // the login of a hotspot must come up in any case. the system knows what to do about a certificate of its own making, for example
    if (error && !_arrived && [error code] != NSURLErrorCancelled && [_web.delegate isKindOfClass:NSClassFromString(@"WebSheetView")]) {
        NSLog(@"webkit6: the system takes over after error %ld", (long)[error code]);
        NSURLRequest *request = [self requestForAddress:_agreed ? _agreed : _url];
        _systemOnly = YES;
        [self leave];
        W6AppsSystemLoad(_web, request);
        return;
    }
    [self setAgreed:nil];
    if (!error)
        [self showProgress:1];
    id<UIWebViewDelegate> delegate = _web.delegate;
    if (error) {
        if ([delegate respondsToSelector:@selector(webView:didFailLoadWithError:)])
            [delegate webView:_web didFailLoadWithError:error];
        // apple ends the progress after a failure too, the app takes its stop button back by it
        [self showProgress:1];
    } else if ([delegate respondsToSelector:@selector(webViewDidFinishLoad:)])
        [delegate webViewDidFinishLoad:_web];
}

- (void)showProgress:(float)progress {
    if (fabsf(progress - _progress) < 0.01f)
        return;
    _progress = progress;
    if (![_web respondsToSelector:@selector(progressDelegate)])
        return;
    id watcher = [(id)_web progressDelegate];
    if ([watcher respondsToSelector:@selector(webView:progressDidChange:)])
        [watcher webView:_web progressDidChange:progress];
}

// the web view of the system asks its delegate a moment after the call, some callers count on that
- (void)beginWith:(NSURLRequest *)request work:(BOOL (^)(void))work {
    [self activate];
    _dropped = NO;
    [_asked release];
    [_askedURL release];
    _asked = _askedURL = nil;
    unsigned load = ++_loads;
    if (![request mainDocumentURL]) {
        request = [[request mutableCopy] autorelease];
        [(NSMutableURLRequest *)request setMainDocumentURL:[request URL]];
    }
    work = [[work copy] autorelease];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!_web || load != _loads)
            return;
        BOOL wanted = [self askDelegate:request type:UIWebViewNavigationTypeOther];
        if (!_web || load != _loads)
            return;
        if (!wanted) {
            // the load before gave way to this one and nothing else would end it
            if (_loading && !_core && !_pending)
                [self finishWithError:W6Error(NSURLErrorCancelled, _agreed, nil)];
            return;
        }
        _stopping = NO;
        [self startLoading];
        if (load != _loads)
            return;
        [self setAgreed:[[request URL] absoluteString]];
        [self withCore:^{
            [self wake];
            _restoreScroll = 0;
            if (!work())
                [self finishWithError:W6Error(NSURLErrorBadURL, _agreed, nil)];
        }];
    });
}

// searches google no longer takes the way this app asks for them. pictures and shopping want no app name in the address (error 400, "not
// available"), books over http often end on the start page
static BOOL W6SpecialSearch(NSURL *url) {
    if (![[url host] hasPrefix:@"www.google."] || ![[url path] isEqualToString:@"/search"])
        return NO;
    for (NSString *part in [[url query] componentsSeparatedByString:@"&"]) {
        if ([[NSArray arrayWithObjects:@"tbm=isch", @"udm=2", @"tbm=shop", @"udm=28", @"tbm=bks", @"udm=36", @"udm=books", nil] containsObject:part])
            return YES;
    }
    return NO;
}

static NSString *W6QueryValue(NSURL *url, NSString *name) {
    for (NSString *part in [[url query] componentsSeparatedByString:@"&"]) {
        if ([part hasPrefix:name])
            return [[[part substringFromIndex:[name length]] stringByReplacingOccurrencesOfString:@"+" withString:@" "] stringByReplacingPercentEscapesUsingEncoding:NSUTF8StringEncoding];
    }
    return nil;
}

static NSString *W6Address(NSURL *url) {
    if (!W6SpecialSearch(url))
        return [url absoluteString];
    NSMutableArray *kept = [NSMutableArray array];
    for (NSString *part in [[url query] componentsSeparatedByString:@"&"]) {
        if (![part isEqualToString:@"client=mobilesearchapp"] && ![part isEqualToString:@"source=mobilesearchapp"])
            [kept addObject:part];
    }
    return [NSString stringWithFormat:@"https://%@/search?%@", [url host], [kept componentsJoinedByString:@"&"]];
}

- (void)loadRequest:(NSURLRequest *)request {
    // the caller can reuse a mutable request before the delegate gets its turn
    request = [[request copy] autorelease];
    NSString *method = [request HTTPMethod];
    NSMutableString *lines = [NSMutableString string];
    NSDictionary *fields = [request allHTTPHeaderFields];
    for (NSString *name in fields) {
        // cookies come from the store of the app
        if ([name caseInsensitiveCompare:@"Cookie"] && [name caseInsensitiveCompare:@"Accept-Encoding"])
            [lines appendFormat:@"%@: %@\n", name, [fields objectForKey:name]];
    }
    NSData *body = [[[request HTTPBody] retain] autorelease];
    BOOL plain = (!method || [method isEqualToString:@"GET"]) && ![lines length] && ![body length];
    [self beginWith:request work:^BOOL {
        char error[256] = { 0 };
        W6GiveCookies([[NSHTTPCookieStorage sharedHTTPCookieStorage] cookiesForURL:[request URL]]);
        if (!plain) {
            NSString *full = [[request URL] absoluteString];
            [self setAgreed:full];
            return websix_core_load_request(_core, [full UTF8String], [method UTF8String], [lines UTF8String], [body bytes], [body length], error, sizeof error) != 0;
        }
        NSString *address = W6Address([request URL]);
        [self setAgreed:address];
        if (![address isEqualToString:[[request URL] absoluteString]])
            _asked = [[[request URL] absoluteString] copy];
        return websix_core_load(_core, [address UTF8String], error, sizeof error) != 0;
    }];
}

- (void)loadHTML:(NSString *)html address:(NSURL *)url {
    html = [[html copy] autorelease];
    [self beginWith:[self requestForAddress:[url absoluteString]] work:^BOOL {
        const char *text = [html UTF8String];
        return text && websix_core_load_html(_core, text, [html lengthOfBytesUsingEncoding:NSUTF8StringEncoding], [[url absoluteString] UTF8String]);
    }];
}

- (void)loadAgain {
    NSString *address = [[_url retain] autorelease];
    int scroll = _restoreScroll;
    if (!address)
        return;
    _dropped = NO;
    [self setAgreed:address];
    [self withCore:^{
        char error[256] = { 0 };
        _restoreScroll = scroll;
        int count = (int)[_kept count];
        const char **list = count && _keptPlace >= 0 && _keptPlace < count ? malloc(count * sizeof *list) : NULL;
        if (list) {
            for (int i = 0; i < count; ++i)
                list[i] = [[_kept objectAtIndex:i] UTF8String];
            websix_core_seed_history(_core, list, count, _keptPlace);
            free(list);
            _place = _keptPlace;
            websix_core_go(_core, 0);
        } else
            websix_core_load(_core, [address UTF8String], error, sizeof error);
    }];
}

- (void)reload {
    if (_url && ![self askDelegate:[self request] type:UIWebViewNavigationTypeReload])
        return;
    _stopping = NO;
    if (!_core) {
        [self loadAgain];
        return;
    }
    [self wake];
    // a page that never came has nothing to reload
    if (_url && websix_core_reload(_core))
        [self startLoading];
    else if (_agreed)
        [self loadRequest:[self requestForAddress:_agreed]];
}

- (void)stop {
    ++_loads;
    if (_loading && _core && !_pending) {
        _stopping = YES;
        websix_core_stop(_core);
        return;
    }
    [_pending release];
    _pending = nil;
    if (_loading)
        [self finishWithError:W6Error(NSURLErrorCancelled, _agreed, nil)];
}

- (BOOL)canGo:(int)offset {
    if (!_core)
        return _dropped && _keptPlace + offset >= 0 && _keptPlace + offset < (int)[_kept count];
    return offset < 0 ? websix_core_can_go_back(_core) != 0 : websix_core_can_go_forward(_core) != 0;
}

- (void)go:(int)offset {
    if (![self canGo:offset])
        return;
    if (!_core) {
        _keptPlace += offset;
        NSNumber *row = [_rows objectForKey:[NSNumber numberWithInt:_keptPlace]];
        _restoreScroll = [row intValue];
        [_url release];
        _url = [[_kept objectAtIndex:_keptPlace] retain];
        [self loadAgain];
        return;
    }
    [self wake];
    _goingTo = _place + offset;
    offset < 0 ? websix_core_back(_core) : websix_core_forward(_core);
}

// what the app knows the page by
- (NSString *)address {
    if (!_url || !_askedURL)
        return _url;
    // the page writes itself other addresses for the same search
    NSURL *now = [NSURL URLWithString:_url];
    return W6SpecialSearch(now) && [W6QueryValue(now, @"q=") isEqualToString:W6QueryValue([NSURL URLWithString:_askedURL], @"q=")] ? _asked : _url;
}

- (NSURLRequest *)request { return [self requestForAddress:[self address]]; }

- (NSString *)evaluate:(NSString *)script {
    if (![script length])
        return @"";
    // asked twice a second by the google app, a busy page would hold it up each time
    if ([script hasPrefix:@"JSON.stringify({"] && [script rangeOfString:@"window.location.href.replace(window.location.hash, '')"].length && [script rangeOfString:@"document.title"].length) {
        NSString *address = _url ? [self address] : @"about:blank";
        NSRange hash = [address rangeOfString:@"#"];
        if (hash.length)
            address = [address substringToIndex:hash.location];
        NSDictionary *state = @{ @"url": address, @"title": _url && _title ? _title : @"" };
        NSData *json = [NSJSONSerialization dataWithJSONObject:state options:0 error:NULL];
        return json ? [[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding] autorelease] : @"";
    }
    BOOL wipe = [script isEqualToString:@"document.body.innerHTML = ''"];
    if (wipe) {
        _wiped = YES;
        [_view clearFrame];
    }
    if (!_core || !_url || (_parked && W6IsGoogle()))
        return @"";
    if (_parked) {
        _parkedAt = CACurrentMediaTime();
        [self wake];
    }
    CFTimeInterval began = CACurrentMediaTime();
    char *text = websix_core_evaluate(_core, [script UTF8String], wipe ? 0 : _loading ? 600 : 2500);
    NSString *answer = text ? [NSString stringWithUTF8String:text] : nil;
    free(text);
    if (CACurrentMediaTime() - began > 0.25)
        NSLog(@"webkit6: a script of the app took %.2f s", CACurrentMediaTime() - began);
    return answer ? answer : @"";
}

#pragma mark scrolling

- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    if (context == &W6PageKey)
        [self followScroll];
    else
        [super observeValueForKeyPath:path ofObject:object change:change context:context];
}

- (CGFloat)lowestOffset { return MAX((CGFloat)0, _scroll.contentSize.height - _scroll.bounds.size.height); }

// the scroll view moved: the view stays over its visible part and the core goes to the same row. at both ends the view moves along
- (void)pageViewTouched:(W6PageView *)view {
    (void)view;
    W6Link.frameInterval = 1;
}

- (void)followScroll {
    if (_shown && W6Link.frameInterval != 1)
        W6Link.frameInterval = 1;
    if (!_active || _syncing)
        return;
    int row = (int)floorf(MIN(MAX((CGFloat)0, _scroll.contentOffset.y), [self lowestOffset]));
    CGRect frame = _view.frame;
    if (frame.origin.y != row) {
        frame.origin.y = row;
        _view.frame = frame;
    }
    if (!_core || _wiped)
        return;
    int left = row + _top - _coreY;
    while (left) {
        int moved = websix_core_scroll(_core, left);
        if (!moved)
            break;
        _coreY += moved;
        left -= moved;
    }
    [_view syncScrollOffset];
}

// the page got longer or went somewhere by itself
- (void)placeScroll {
    int bottom;
    CGSize size = _scroll.bounds.size;
    websix_core_scroll_range(_core, &_top, &bottom);
    CGSize content = CGSizeMake(size.width, bottom - _top + size.height);
    if (_restoreScroll && (_scroll.dragging || _state == WEBSIX_LOAD_FAILED))
        _restoreScroll = 0;
    // as soon as the page is long enough, or has all it gets
    if (_restoreScroll && _committed && (bottom >= _restoreScroll || _state == WEBSIX_LOAD_COMPLETE)) {
        websix_core_scroll(_core, _restoreScroll - websix_core_scroll_y(_core));
        _restoreScroll = 0;
    }
    int now = websix_core_scroll_y(_core);
    BOOL jumped = now != _coreY;
    if (!CGSizeEqualToSize(_scroll.contentSize, content)) {
        // a shorter page must not send the core anywhere by moving the offset
        _syncing = YES;
        _scroll.contentSize = content;
        _syncing = NO;
        if (!jumped)
            [self followScroll];
    }
    if (!jumped)
        return;
    _coreY = now;
    // the first row lies under a bar the app lets the page shine through
    CGPoint offset = CGPointMake(_scroll.contentOffset.x, now == _top ? -_scroll.contentInset.top : now - _top);
    if (fabs(offset.y - _scroll.contentOffset.y) >= 1)
        [_scroll setContentOffset:offset animated:NO];
    [self followScroll];
}

- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)gesture {
    if (gesture != _pan || !_core)
        return _core != NULL;
    if (_view.zoomScale > 1.0f)
        return YES;
    CGPoint way = [_pan translationInView:_view], point = [_pan locationInView:_view];
    BOOL across = fabs(way.x) > fabs(way.y);
    int restX = 0, restY = 0;
    int stepX = across ? (way.x > 0 ? -1 : 1) : 0, stepY = across ? 0 : (way.y > 0 ? -1 : 1);
    websix_core_scroll_inner(_core, (int)(point.x - way.x), (int)(point.y - way.y), stepX, stepY, &restX, &restY);
    _innerPan = restX != stepX || restY != stepY;
    // a drag across goes to the page in any case, its scripts may move something by it
    return _innerPan || across;
}

// changing between the panes of the app by a drag goes on beside a page that has no use for it
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gesture shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)other {
    return gesture == _pan && !_innerPan && ![other isKindOfClass:[UITapGestureRecognizer class]] && ![other.view isDescendantOfView:_view] && other != _scroll.panGestureRecognizer;
}

- (void)tellHeld {
    int held = W6PageDegrees() + 1;
    if (held == _held)
        return;
    _held = held;
    websix_core_set_orientation(_core, held - 1);
}

- (void)layout {
    CGSize size = _scroll.bounds.size;
    if (size.width < 1 || size.height < 1)
        return;
    BOOL turned = fabs(_view.frame.size.width - size.width) >= 1;
    CGRect frame = CGRectMake(0, _view.frame.origin.y, size.width, size.height + 1);
    if (!CGSizeEqualToSize(_view.frame.size, frame.size)) {
        if (turned)
            [_view clearFrame];
        _view.frame = frame;
        _view.contentScaleFactor = [UIScreen mainScreen].scale;
    }
    if (_view.superview == _scroll && [_scroll.subviews lastObject] != _view && [[_scroll.subviews lastObject] isKindOfClass:NSClassFromString(@"UIWebBrowserView")])
        [_scroll bringSubviewToFront:_view];
    if (!_core)
        return;
    CGFloat height = size.height;
    BOOL typing = [_view isFirstResponder];
    if (typing && !CGRectIsEmpty(W6KeyboardFrame) && _web.window) {
        CGRect keys = [_web convertRect:[_web.window convertRect:W6KeyboardFrame fromWindow:nil] fromView:nil];
        height -= MAX((CGFloat)0, CGRectGetMaxY(_web.bounds) - CGRectGetMinY(keys));
    }
    height = MAX((CGFloat)80, floorf(height));
    float raster = _view.rasterFactor;
    BOOL first = _coreSize.width < 1;
    if (!first && fabs(_coreSize.width - size.width) < 1 && fabs(_coreSize.height - height) < 1 && raster == _coreRaster) {
        [self tellHeld];
        return;
    }
    _coreSize = CGSizeMake(size.width, height);
    _coreRaster = raster;
    float scale = _view.contentScaleFactor;
    websix_core_resize_display(_core, (unsigned)size.width, (unsigned)height, scale, scale * raster);
    [self tellHeld];
    if (typing)
        websix_core_reveal_input(_core);
}

#pragma mark every frame

- (CGRect)place { return [_web convertRect:_web.bounds toView:nil]; }

- (BOOL)onStage {
    if (!_active || !_web.window)
        return NO;
    for (UIView *view = _web; view; view = view.superview) {
        if (view.hidden || view.alpha < 0.01f)
            return NO;
    }
    CGRect left = CGRectIntersection([self place], _web.window.bounds);
    return left.size.width >= 1 && left.size.height >= 1;
}

// the app leaves the results where they are when a page comes over them
- (BOOL)under:(W6AppsPage *)other {
    if (other->_web.window != _web.window || ![other onStage])
        return NO;
    CGRect mine = [self place], its = [other place], both = CGRectIntersection(mine, its);
    if (CGRectIsNull(both) || both.size.width * both.size.height < 0.7f * mine.size.width * mine.size.height)
        return NO;
    UIView *branch = _web;
    while (branch.superview && ![other->_web isDescendantOfView:branch.superview])
        branch = branch.superview;
    UIView *second = other->_web;
    while (second.superview && second.superview != branch.superview)
        second = second.superview;
    NSArray *order = branch.superview.subviews;
    return [order indexOfObjectIdenticalTo:second] > [order indexOfObjectIdenticalTo:branch];
}

- (BOOL)seen {
    if (![self onStage])
        return NO;
    for (CFIndex i = 0; i < CFArrayGetCount(W6Pages); ++i) {
        W6AppsPage *other = (id)CFArrayGetValueAtIndex(W6Pages, i);
        if (other != self && [self under:other])
            return NO;
    }
    return YES;
}

- (BOOL)busy { return _core && _shown && (CACurrentMediaTime() - _lastScene < 0.2 || _view.active || _scroll.dragging || _scroll.decelerating || _state == WEBSIX_LOAD_LOADING || websix_core_painting(_core)); }

- (void)restAtTime:(CFTimeInterval)time {
    if (_parked)
        return;
    if (!_parking) {
        if (time - _parkedAt < (W6IsGoogle() ? 3 : 20) || _loading || websix_core_state(_core) == WEBSIX_LOAD_LOADING)
            return;
        _parkedAt = time;
        _parking = YES;
        websix_core_park(_core);
        return;
    }
    int parked = websix_core_parked(_core);
    if (!parked)
        return;
    _parking = NO;
    _parked = parked > 0;
}

- (void)pumpAtTime:(CFTimeInterval)time {
    BOOL seen = [self seen];
    if (seen != _shown) {
        _shown = seen;
        _parkedAt = time;
        if (seen)
            [self wake];
        else {
            [_view stopFling];
            if ([_view isFirstResponder])
                [_view resignFirstResponder];
        }
    }
    if (seen && _dropped && !_core && !_pending)
        [self loadAgain];
    if (!_core)
        return;
    [[self retain] autorelease];
    if (!_shown) {
        websix_core_drop_dialog(_core);
        [self restAtTime:time];
        if (_parked)
            return;
    } else
        [self layout];
    [self watchQuestions];
    if (!_core)
        return;
    if (_shown) {
        [_view advanceFlingAtTime:time];
        [_view updateInput];
    }
    websix_media_request media;
    while (websix_core_take_media(_core, &media))
        [self handleMedia:&media];
    [self followState];
    if (!_core)
        return;
    if (!_wiped)
        [self placeScroll];
    websix_scene *scene = websix_core_take_scene(_core);
    if (scene) {
        _lastScene = time;
        if (!_wiped)
            [_view showScene:scene];
        websix_scene_release(scene);
        // a page of the home screen keeps the picture of its start up until it hears of this
        if (_committed && !_wiped && [_web.delegate respondsToSelector:@selector(swapWebViewForImageViewOnlyIfReady)]
            && [_web.delegate respondsToSelector:@selector(uiWebView:didFirstLayoutInFrame:)])
            [(id)_web.delegate uiWebView:_web didFirstLayoutInFrame:nil];
    } else if (_shown)
        [_view syncScrollOffset];
    [_view showMediaPlayers:[_players allValues] excluding:_video ? _video.mediaID : _leavingVideo];
    if (_shown)
        [_view updateSelection];
    [self watchDownloads];
}

static int W6ErrorCode(websix_page_error error) {
    switch (error) {
    case WEBSIX_PAGE_ERROR_DNS: return NSURLErrorCannotFindHost;
    case WEBSIX_PAGE_ERROR_CONNECTION: return NSURLErrorCannotConnectToHost;
    case WEBSIX_PAGE_ERROR_TIMEOUT: return NSURLErrorTimedOut;
    case WEBSIX_PAGE_ERROR_CERTIFICATE: return NSURLErrorServerCertificateUntrusted;
    case WEBSIX_PAGE_ERROR_TLS: return NSURLErrorSecureConnectionFailed;
    case WEBSIX_PAGE_ERROR_INTERRUPTED: return NSURLErrorNetworkConnectionLost;
    default: return NSURLErrorUnknown;
    }
}

- (void)tookPlace {
    int place = -1;
    char none;
    websix_core_history(_core, &none, 1, &place);
    if (place < 0 || place == _place) {
        _goingTo = -1;
        return;
    }
    if (!_rows)
        _rows = [[NSMutableDictionary alloc] init];
    // the rows are still those of the page before
    [_rows setObject:[NSNumber numberWithInt:_coreY] forKey:[NSNumber numberWithInt:_place]];
    // the way back may skip pages that only led on
    BOOL arrived = _goingTo == place || (_goingTo >= 0 && _goingTo < _place && place < _goingTo);
    NSNumber *row = arrived ? [_rows objectForKey:[NSNumber numberWithInt:place]] : nil;
    if (row)
        _restoreScroll = [row intValue];
    _place = place;
    _goingTo = -1;
}

// the addresses of the history, place is the one the page is at
- (NSArray *)historyAt:(int *)place {
    NSMutableData *list = [NSMutableData dataWithLength:64 * 1024];
    int count = websix_core_history(_core, [list mutableBytes], [list length], place);
    NSMutableArray *found = [NSMutableArray array];
    const char *text = [list bytes];
    for (int i = 0; i < count; ++i, text += strlen(text) + 1) {
        NSString *address = [NSString stringWithUTF8String:text];
        [found addObject:address ? address : @""];
    }
    return found;
}

// the window for the login of a hotspot asks the engine of the system for the address and the title over its page
- (void)tellSheet:(BOOL)title {
    id sheet = _web.delegate;
    if (![sheet isKindOfClass:NSClassFromString(@"WebSheetView")])
        return;
    static const char *const names[] = { "titleView", "headerView", "_titleView", "_headerView" };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        Ivar ivar = class_getInstanceVariable(object_getClass(sheet), names[i]);
        id bar = ivar ? object_getIvar(sheet, ivar) : nil;
        if (![bar respondsToSelector:@selector(setURLString:)])
            continue;
        if (title)
            [bar setPageTitle:_title];
        else
            [bar setURLString:_url];
        return;
    }
}

- (void)followState {
    int before = _state;
    unsigned navigations = websix_core_navigations(_core);
    _state = websix_core_state(_core);
    // a small page came and was complete since the last look, the app hears of it all the same
    BOOL missed = navigations != _navigations && _state == WEBSIX_LOAD_COMPLETE && !_loading && !_pending;
    _navigations = navigations;
    unsigned serial = websix_core_history_serial(_core);
    const char *text = websix_core_url(_core);
    BOOL committed = serial != _historySerial;
    if (committed) {
        _historySerial = serial;
        _wiped = NO;
        _committed = YES;
        _arrived = _arrived || _state != WEBSIX_LOAD_FAILED;
        [self tookPlace];
        if (!_restoreScroll && _scroll.contentInset.top > 0 && !_scroll.dragging)
            [_scroll setContentOffset:CGPointMake(_scroll.contentOffset.x, -_scroll.contentInset.top) animated:NO];
    }
    // while a page is on its way the address of the core is already the new one
    if ((committed || (_state == WEBSIX_LOAD_COMPLETE && _url)) && text && *text && !(_url && !strcmp(text, [_url UTF8String]))) {
        NSString *now = [NSString stringWithUTF8String:text];
        if (now) {
            [_url release];
            _url = [now retain];
        }
    }
    if (committed)
        [self tellSheet:NO];
    if (committed && _asked && !_askedURL)
        _askedURL = [_url copy];
    const char *title = websix_core_title(_core);
    if (!title)
        title = "";
    if (!_title || strcmp(title, [_title UTF8String])) {
        [_title release];
        _title = [[NSString alloc] initWithUTF8String:title];
        if (_committed)
            [self tellSheet:YES];
    }
    if (_state == WEBSIX_LOAD_LOADING) {
        if (before != WEBSIX_LOAD_LOADING)
            [_view resetZoom];
        [self startLoading];
        [self showProgress:websix_core_progress(_core)];
        return;
    }
    if (missed) {
        [_view resetZoom];
        [self startLoading];
    }
    if ((_stopping || (_state == WEBSIX_LOAD_FAILED && before != WEBSIX_LOAD_FAILED)) && !_pending) {
        // a host that is not there fails before a frame has seen it load
        [self startLoading];
        // the page from before is still the one on the screen
        int place = -1;
        NSArray *list = [self historyAt:&place];
        if (place >= 0 && place < (int)[list count]) {
            [_url release];
            _url = [[list objectAtIndex:place] copy];
        }
    }
    if (_loading && !_pending) {
        NSString *address = _agreed ? _agreed : _url;
        if (_stopping)
            [self finishWithError:W6Error(NSURLErrorCancelled, address, nil)];
        else if (_state == WEBSIX_LOAD_FAILED) {
            const char *status = websix_core_status(_core);
            NSString *reason = W6TCore([NSString stringWithUTF8String:status ? status : ""]);
            [self finishWithError:W6Error(W6ErrorCode(websix_core_page_error(_core)), address, reason)];
            // the pages of the settings have an error page of their own, results and tabs say nothing at all
            if (_core && _shown && [reason length] && [_web isKindOfClass:NSClassFromString(@"GMOWebView")])
                [self tell:reason];
        } else
            [self finishWithError:nil];
    }
    if (!_core)
        return;
    if (_shown && !_reportedEmpty && !_alert && _state == WEBSIX_LOAD_COMPLETE && ![W6Settings largeScripts] && websix_core_empty_page(_core)) {
        _reportedEmpty = YES;
        [self askKind:W6AlertScripts title:[[NSURL URLWithString:_url] host] message:W6Text(@"This page stays empty without its large scripts. They need a lot of memory and make the iPhone slow.")
              confirm:W6Text(@"Allow")];
    }
}

#pragma mark questions

- (void)askKind:(int)kind title:(NSString *)title message:(NSString *)message confirm:(NSString *)confirm {
    _alertKind = kind;
    _alert = [[UIAlertView alloc] initWithTitle:title message:message delegate:self
                              cancelButtonTitle:kind == W6AlertFailure ? @"OK" : W6Text(kind == W6AlertPlace ? @"Don’t Allow" : @"Cancel")
                              otherButtonTitles:confirm, nil];
    if (kind == W6AlertAuth)
        _alert.alertViewStyle = UIAlertViewStyleLoginAndPasswordInput;
    [_alert show];
}

- (void)tell:(NSString *)message {
    if (!_alert && _shown && [message length])
        [self askKind:W6AlertFailure title:W6Text(@"Cannot Open Page") message:message confirm:nil];
}

- (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)index {
    if (alert != _alert)
        return;
    BOOL confirmed = index != alert.cancelButtonIndex;
    if (_core && _alertKind == W6AlertAuth) {
        NSString *user = [[alert textFieldAtIndex:0] text], *password = [[alert textFieldAtIndex:1] text];
        websix_core_auth_respond(_core, _alertID, confirmed ? [user ? user : @"" UTF8String] : NULL, confirmed ? [password ? password : @"" UTF8String] : NULL);
    } else if (_core && _alertKind == W6AlertPlace)
        websix_core_geolocation_answer(_core, _alertID, confirmed);
    else if (_core && _alertKind == W6AlertScripts && confirmed) {
        websix_large_scripts_set_site([[[NSURL URLWithString:_url] host] UTF8String], 1);
        [self reload];
    } else if (_core && _alertKind == W6AlertScript)
        websix_core_answer_dialog(_core, _alertID, confirmed || alert.numberOfButtons == 1, alert.alertViewStyle == UIAlertViewStylePlainTextInput ? [[[alert textFieldAtIndex:0] text] UTF8String] : NULL);
    [_alert autorelease];
    _alert = nil;
}

// the controller that can put something over the app
- (UIViewController *)root {
    UIViewController *root = _web.window.rootViewController;
    while (root.presentedViewController)
        root = root.presentedViewController;
    return root;
}

- (UIView *)stage { return [self root].view; }

- (void)followAddress:(NSString *)address kind:(websix_navigation_kind)kind {
    if ([address isEqualToString:_agreed] || (_asked && !_askedURL && W6SpecialSearch([NSURL URLWithString:address]))) {
        websix_core_answer_external(_core, 0);
        return;
    }
    UIWebViewNavigationType type = kind == WEBSIX_NAVIGATION_LINK ? UIWebViewNavigationTypeLinkClicked : kind == WEBSIX_NAVIGATION_FORM ? UIWebViewNavigationTypeFormSubmitted : UIWebViewNavigationTypeOther;
    NSMutableURLRequest *request = (NSMutableURLRequest *)[self requestForAddress:address];
    if (_url)
        [request setValue:_url forHTTPHeaderField:@"Referer"];
    size_t length = 0;
    void *body = websix_core_external_post(_core, &length);
    if (body) {
        [request setHTTPMethod:@"POST"];
        [request setHTTPBody:[NSData dataWithBytesNoCopy:body length:length]];
    }
    unsigned load = _loads;
    BOOL wanted = request && [self askDelegate:request type:type];
    if (!_core)
        return;
    // the delegate may have sent the view elsewhere meanwhile
    if (load != _loads)
        wanted = NO;
    if (wanted)
        [self setAgreed:address];
    websix_core_answer_external(_core, !wanted);
    if (!wanted && _loading && load == _loads) {
        // a redirect the app takes over ends the load
        websix_core_stop(_core);
        [self finishWithError:[NSError errorWithDomain:@"WebKitErrorDomain" code:102 userInfo:nil]];
    }
}

- (void)openOutside:(NSString *)address {
    NSMutableURLRequest *request = (NSMutableURLRequest *)[self requestForAddress:address];
    [request setMainDocumentURL:_url ? [NSURL URLWithString:_url] : nil];
    BOOL tapped = websix_core_external_kind(_core) == WEBSIX_NAVIGATION_LINK;
    unsigned load = _loads;
    if (!request || ![self askDelegate:request type:tapped ? UIWebViewNavigationTypeLinkClicked : UIWebViewNavigationTypeOther] ||
        !_web || !_core || load != _loads)
        return;
    // most of these are words from the page to its app, only a tap opens another one
    if (!tapped)
        return;
    // the phone asks before it calls
    if ([[address lowercaseString] hasPrefix:@"tel:"])
        address = [@"telprompt:" stringByAppendingString:[address substringFromIndex:4]];
    NSURL *url = [NSURL URLWithString:address];
    if (url)
        [[UIApplication sharedApplication] openURL:url];
}

- (void)dropWindow {
    if (_window)
        websix_core_destroy_async(_window);
    _window = NULL;
}

// a window the page opened: the app has one place for pages, so its address goes there as a link
- (void)watchWindow {
    if (!_window) {
        _window = websix_core_take_popup(_core);
        _windowTime = CACurrentMediaTime();
    }
    if (!_window)
        return;
    const char *url = websix_core_url(_window);
    if (url && !strncmp(url, "http", 4)) {
        NSURLRequest *request = [self requestForAddress:[NSString stringWithUTF8String:url]];
        [self dropWindow];
        if (request && [self askDelegate:request type:UIWebViewNavigationTypeLinkClicked])
            [self loadRequest:request];
    } else if (CACurrentMediaTime() - _windowTime > 10)
        [self dropWindow];
}

- (void)watchQuestions {
    char address[4096];
    int universal = 0;
    while (_core && websix_core_take_external(_core, address, sizeof address, &universal)) {
        NSString *text = [NSString stringWithUTF8String:address];
        if (universal)
            [self followAddress:text kind:websix_core_external_kind(_core)];
        else
            [self openOutside:text];
    }
    if (!_core)
        return;
    if (!_shown)
        return;
    [self watchWindow];
    if (!_core)
        return;
    int accuracy = 0;
    int wanted = websix_core_geolocation_wanted(_core, &accuracy);
    if (wanted && !_location)
        _location = [[W6Location alloc] init];
    [_location updateForCore:_core wanted:wanted != 0 highAccuracy:accuracy != 0];
    websix_notification_request notification;
    while (websix_core_take_notification_request(_core, &notification))
        websix_core_notification_answer(_core, notification.id, 0);
    if (_alert || _sheet || _control || _picker || _web.window.rootViewController.presentedViewController)
        return;
    websix_dialog dialog;
    if (websix_core_take_dialog(_core, &dialog)) {
        _alertID = dialog.id;
        _alertKind = W6AlertScript;
        BOOL alone = dialog.kind == WEBSIX_DIALOG_ALERT;
        _alert = [[UIAlertView alloc] initWithTitle:[NSString stringWithUTF8String:dialog.host] message:[NSString stringWithUTF8String:dialog.message] delegate:self
                                  cancelButtonTitle:alone ? @"OK" : W6Text(@"Cancel") otherButtonTitles:alone ? nil : @"OK", nil];
        if (dialog.kind == WEBSIX_DIALOG_PROMPT) {
            _alert.alertViewStyle = UIAlertViewStylePlainTextInput;
            [_alert textFieldAtIndex:0].text = [NSString stringWithUTF8String:dialog.value];
        }
        [_alert show];
        return;
    }
    websix_auth_request auth;
    if (websix_core_take_auth(_core, &auth)) {
        _alertID = auth.id;
        NSString *message = auth.realm[0] ? [NSString stringWithUTF8String:auth.realm] : nil;
        [self askKind:W6AlertAuth title:[NSString stringWithUTF8String:auth.host] message:message confirm:W6Text(@"Log In")];
        return;
    }
    websix_geolocation_request place;
    if (websix_core_take_geolocation_request(_core, &place)) {
        _alertID = place.id;
        [self askKind:W6AlertPlace title:[NSString stringWithUTF8String:place.origin] message:W6Text(@"May this website use your current location?") confirm:W6Text(@"Allow")];
        return;
    }
    websix_hit hit;
    if (websix_core_take_hit(_core, &hit)) {
        [self offerHit:&hit];
        return;
    }
    [self watchControls];
}

- (void)offerHit:(const websix_hit *)hit {
    [_sheetLink release];
    [_sheetImage release];
    _sheetLink = hit->link[0] ? [[NSString alloc] initWithUTF8String:hit->link] : nil;
    _sheetImage = hit->image[0] ? [[NSString alloc] initWithUTF8String:hit->image] : nil;
    if (!_sheetLink && !_sheetImage)
        return;
    _sheet = [[UIActionSheet alloc] initWithTitle:_sheetLink ? _sheetLink : _sheetImage delegate:self cancelButtonTitle:nil destructiveButtonTitle:nil otherButtonTitles:nil];
    if (_sheetLink)
        [_sheet addButtonWithTitle:W6Text(@"Open")];
    if (_sheetImage)
        [_sheet addButtonWithTitle:W6Text(@"Save Image")];
    [_sheet addButtonWithTitle:W6Text(@"Copy")];
    _sheet.cancelButtonIndex = [_sheet addButtonWithTitle:W6Text(@"Cancel")];
    [_sheet showInView:[self stage]];
}

- (void)actionSheet:(UIActionSheet *)sheet didDismissWithButtonIndex:(NSInteger)index {
    if (sheet != _sheet)
        return;
    NSString *pressed = index >= 0 && index != sheet.cancelButtonIndex ? [sheet buttonTitleAtIndex:index] : nil;
    [_sheet autorelease];
    _sheet = nil;
    if (!pressed)
        return;
    if ([pressed isEqualToString:W6Text(@"Open")]) {
        NSURLRequest *request = [self requestForAddress:_sheetLink];
        if (request && [self askDelegate:request type:UIWebViewNavigationTypeLinkClicked])
            [self loadRequest:request];
    } else if ([pressed isEqualToString:W6Text(@"Copy")]) {
        NSURL *link = _sheetLink ? [NSURL URLWithString:_sheetLink] : nil;
        if (link)
            [UIPasteboard generalPasteboard].URL = link;
        else
            [UIPasteboard generalPasteboard].string = _sheetImage;
    } else if ([pressed isEqualToString:W6Text(@"Save Image")] && _core) {
        if (!_photos)
            _photos = [[NSMutableSet alloc] init];
        [_photos addObject:_sheetImage];
        websix_core_download(_core, [_sheetImage UTF8String]);
    }
}

// a file the page handed over: a picture goes to the photos when that was asked for, others are shown by the viewer of the system
- (void)watchDownloads {
    websix_download list[8];
    int count = _shown ? websix_downloads_list(list, 8) : 0;
    for (int i = 0; i < count; ++i) {
        if (list[i].state == WEBSIX_DOWNLOAD_FAILED) {
            websix_download_forget(list[i].id);
            [self tell:W6TCore([NSString stringWithUTF8String:list[i].error])];
        }
        if (list[i].state == WEBSIX_DOWNLOAD_DONE && !_opener && !_web.window.rootViewController.presentedViewController) {
            websix_download_forget(list[i].id);
            [self openFile:[NSString stringWithUTF8String:list[i].path]];
        }
    }
}

- (void)openFile:(NSString *)path {
    UIImage *image = [_photos count] ? [UIImage imageWithContentsOfFile:path] : nil;
    if (image) {
        [_photos removeObject:[_photos anyObject]];
        UIImageWriteToSavedPhotosAlbum(image, nil, NULL, NULL);
        [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
        return;
    }
    _opener = [[UIDocumentInteractionController interactionControllerWithURL:[NSURL fileURLWithPath:path]] retain];
    _opener.delegate = self;
    if ([_opener presentPreviewAnimated:YES] || [_opener presentOptionsMenuFromRect:CGRectZero inView:[self stage] animated:YES])
        return;
    [_opener autorelease];
    _opener = nil;
    [self askKind:W6AlertFailure title:[path lastPathComponent] message:W6Text(@"No app on this iPhone opens this file.") confirm:nil];
}

- (UIViewController *)documentInteractionControllerViewControllerForPreview:(UIDocumentInteractionController *)controller {
    (void)controller;
    return [self root];
}
- (void)documentInteractionControllerDidEndPreview:(UIDocumentInteractionController *)controller {
    if (controller == _opener) {
        [_opener autorelease];
        _opener = nil;
    }
}
- (void)documentInteractionControllerDidDismissOptionsMenu:(UIDocumentInteractionController *)controller {
    [self documentInteractionControllerDidEndPreview:controller];
}

- (void)watchControls {
    websix_core *core = _core;
    UIView *host = [self stage];
    static websix_choice *choice;
    if (!choice)
        choice = (websix_choice *)malloc(sizeof(websix_choice));
    if (choice && websix_core_take_choice(core, choice)) {
        NSMutableArray *texts = [NSMutableArray array], *flags = [NSMutableArray array];
        for (int i = 0; i < choice->count; ++i) {
            NSString *text = [NSString stringWithUTF8String:choice->items[i].text];
            [texts addObject:text ? text : @""];
            [flags addObject:[NSNumber numberWithInt:choice->items[i].flags]];
        }
        unsigned identifier = choice->id;
        if (choice->multiple)
            _control = [[W6Pickers presentMultipleChoicesInView:host title:nil texts:texts flags:flags bottomInset:0 completion:^(NSIndexSet *chosen) {
                [_control release];
                _control = nil;
                int indexes[WEBSIX_CHOICE_MAX];
                int count = chosen ? 0 : -1;
                for (NSUInteger index = chosen ? [chosen firstIndex] : NSNotFound; index != NSNotFound && count < WEBSIX_CHOICE_MAX; index = [chosen indexGreaterThanIndex:index])
                    indexes[count++] = (int)index;
                websix_core_choices_respond(core, identifier, indexes, count);
            }] retain];
        else
            _control = [[W6Pickers presentChoicesInView:host title:nil texts:texts flags:flags selected:choice->selected bottomInset:0 completion:^(NSInteger index) {
                [_control release];
                _control = nil;
                websix_core_choice_respond(core, identifier, (int)index);
            }] retain];
        return;
    }
    websix_file_request file;
    if (websix_core_take_files(core, &file)) {
        unsigned identifier = file.id;
        __block W6FilePicker *picker = nil;
        picker = [[W6FilePicker alloc] initWithHost:[self root] accept:[NSString stringWithUTF8String:file.accept] multiple:file.multiple != 0 bottomInset:0
                                         completion:^(NSArray *paths) {
            if (_picker != picker)
                return;
            W6FilePicker *done = _picker;
            _picker = nil;
            const char *list[64];
            int count = 0;
            for (NSString *path in paths) {
                if (count < 64)
                    list[count++] = [path fileSystemRepresentation];
            }
            websix_core_files_respond(core, identifier, list, count);
            [done release];
        }];
        _picker = picker;
        [picker present];
        return;
    }
    websix_color_request color;
    if (websix_core_take_color(core, &color)) {
        unsigned identifier = color.id;
        _control = [[W6Pickers presentColorInView:host value:[NSString stringWithUTF8String:color.value] bottomInset:0 completion:^(NSString *hex) {
            [_control release];
            _control = nil;
            websix_core_color_respond(core, identifier, [hex UTF8String]);
        }] retain];
        return;
    }
    websix_date_request date;
    if (websix_core_take_date(core, &date)) {
        unsigned identifier = date.id;
        _control = [[W6Pickers presentDateInView:host type:[NSString stringWithUTF8String:date.type] value:[NSString stringWithUTF8String:date.value]
                                         minimum:date.minimum maximum:date.maximum step:date.step bottomInset:0 completion:^(NSString *value) {
            [_control release];
            _control = nil;
            websix_core_date_respond(core, identifier, [value UTF8String]);
        }] retain];
    }
}

#pragma mark video and audio

- (void)handleMedia:(const websix_media_request *)request {
    if (!_players)
        _players = [[NSMutableDictionary alloc] init];
    NSNumber *key = [NSNumber numberWithUnsignedInt:request->id];
    W6MediaPlayer *player = [_players objectForKey:key];
    if (request->command == WEBSIX_MEDIA_OPEN) {
        [player shutDown];
        player = [[[W6MediaPlayer alloc] initWithRequest:request core:_core] autorelease];
        [_players setObject:player forKey:key];
        if (request->replaces && _video.mediaID == request->replaces && player.videoLayer)
            [_video takePlayer:player];
        return;
    }
    [player handleRequest:request];
    if (request->command == WEBSIX_MEDIA_FULLSCREEN) {
        if (request->value > 0) {
            UIViewController *root = [self root];
            if (!player || !player.videoLayer || _video || !_shown || root.presentedViewController) {
                websix_core_media_event(_core, request->id, WEBSIX_MEDIA_FULLSCREEN_LEFT, 0, 0);
                return;
            }
            _video = [[W6VideoController alloc] initWithPlayer:player title:player.title];
            _video.delegate = self;
            [root presentViewController:_video animated:YES completion:nil];
        } else if (_video.mediaID == request->id)
            [self dismissVideoAnimated:YES];
    }
    if (request->command == WEBSIX_MEDIA_CLOSE) {
        if (_video && _video.mediaID == request->id)
            [self dismissVideoAnimated:YES];
        [_players removeObjectForKey:key];
    }
}

- (void)dismissVideoAnimated:(BOOL)animated {
    if (!_video)
        return;
    W6VideoController *controller = _video;
    _video = nil;
    controller.delegate = nil;
    [controller shutDown];
    unsigned mediaID = controller.mediaID;
    _leavingVideo = mediaID;
    // the page is out of the window while the video covers it, so ask the video who showed it
    [controller.presentingViewController dismissViewControllerAnimated:animated completion:^{
        if (_leavingVideo == mediaID)
            _leavingVideo = 0;
        [controller release];
    }];
}

- (void)videoControllerFinished:(W6VideoController *)controller failed:(BOOL)failed {
    (void)failed;
    if (controller != _video)
        return;
    unsigned mediaID = controller.mediaID;
    [self dismissVideoAnimated:YES];
    if (_core)
        websix_core_media_event(_core, mediaID, WEBSIX_MEDIA_FULLSCREEN_LEFT, 0, 0);
}

#pragma mark the page view

- (void)pageView:(W6PageView *)view tappedAtPoint:(CGPoint)point {
    (void)view;
    if (_core)
        websix_core_tap(_core, (int)point.x, (int)point.y);
}
// the view moved the page by itself: a fling out of a block, or a drag over an enlarged page
- (void)pageViewDidScroll:(W6PageView *)view {
    (void)view;
    if (_core)
        [self placeScroll];
}
- (void)pageViewDidChangeRasterFactor:(W6PageView *)view {
    (void)view;
    [self layout];
}
- (void)pageView:(W6PageView *)view shareText:(NSString *)text fromRect:(CGRect)rect {
    (void)view;
    (void)rect;
    UIActivityViewController *share = [[[UIActivityViewController alloc] initWithActivityItems:[NSArray arrayWithObject:text] applicationActivities:nil] autorelease];
    [[self root] presentViewController:share animated:YES completion:nil];
}
@end
