#import "../app/W6Compat.h"
#import "W6Safari.h"
#import "../app/W6Settings.h"
#import "../app/W6Strings.h"
#import "../app/W6SceneView.h"
#import "../app/W6Sheets.h"
#import "../app/W6MediaPlayer.h"
#import "../app/W6VideoController.h"
#import "../app/W6Location.h"
#import "../app/W6Certificates.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include "W6Warm.h"
#include <dlfcn.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

// the most entries the list of a new core is filled with, it holds 32 itself
static const int W6SeedLimit = 24;

id W6Ivar(id object, const char *name) {
    Ivar ivar = object ? class_getInstanceVariable(object_getClass(object), name) : NULL;
    return ivar ? object_getIvar(object, ivar) : nil;
}

void W6SetIvar(id object, const char *name, id value) {
    Ivar ivar = object ? class_getInstanceVariable(object_getClass(object), name) : NULL;
    if (!ivar)
        return;
    id old = object_getIvar(object, ivar);
    if (old == value)
        return;
    object_setIvar(object, ivar, [value retain]);
    [old release];
}

void W6SetFlag(id object, const char *name, BOOL value) {
    Ivar ivar = object ? class_getInstanceVariable(object_getClass(object), name) : NULL;
    if (ivar)
        *((BOOL *)((char *)object + ivar_getOffset(ivar))) = value;
}

// the lock of the web thread of the system, held until the run loop of the main thread goes round
void W6WebLock(void) {
    static void (*lock)(void);
    static BOOL looked;
    if (!looked) {
        looked = YES;
        *(void **)&lock = dlsym(RTLD_DEFAULT, "WebThreadLock");
    }
    if (lock)
        lock();
}

BOOL W6SafariHandlesURL(NSURL *url) {
    NSString *scheme = [[url scheme] lowercaseString];
    return ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"]) && [[url host] length] &&
        ![url user] && ![url password] && [[url absoluteString] lengthOfBytesUsingEncoding:NSUTF8StringEncoding] < 4096;
}

NSString *W6SafariText(NSString *english) {
    static NSDictionary *german;
    static BOOL looked;
    if (!looked) {
        looked = YES;
        NSArray *languages = [NSLocale preferredLanguages];
        if ([languages count] && [[languages objectAtIndex:0] hasPrefix:@"de"])
            german = [[NSDictionary alloc] initWithObjectsAndKeys:@"Öffnen", @"Open", @"In neuer Seite öffnen", @"Open in New Page", @"Kopieren", @"Copy",
                @"Bild sichern", @"Save Image", @"Abbrechen", @"Cancel", @"Erlauben", @"Allow", @"Nicht erlauben", @"Don’t Allow", @"Anmelden", @"Log In",
                @"Große Skripte erlauben", @"Allow Large Scripts", @"Große Skripte aus", @"Large Scripts Off",
                @"Diese Seite bleibt ohne ihre großen Skripte leer. Sie brauchen viel Speicher und machen das iPhone langsam.",
                @"This page stays empty without its large scripts. They need a lot of memory and make the iPhone slow.",
                @"Seite kann nicht geöffnet werden", @"Cannot Open Page", @"Darf diese Website deinen aktuellen Ort verwenden?",
                @"May this website use your current location?", @"Keine App auf diesem iPhone öffnet diese Datei.", @"No app on this iPhone opens this file.",
                @"Serveridentität kann nicht überprüft werden", @"Cannot Verify Server Identity", @"Fortfahren", @"Continue",
                @"Safari kann die Identität von „%@“ nicht überprüfen. Möchtest du trotzdem fortfahren?", @"Safari can’t verify the identity of “%@”. Would you like to continue anyway?",
                @"Safari kann die Seite nicht öffnen, da der Server nicht gefunden werden kann.", @"Safari cannot open the page because the server cannot be found.",
                @"Safari kann die Seite nicht öffnen, da keine Verbindung zum Server aufgebaut werden konnte.", @"Safari cannot open the page because it could not connect to the server.",
                @"Safari kann die Seite nicht öffnen, da der Server nicht mehr reagiert.", @"Safari could not open the page because the server stopped responding.",
                @"Safari kann die Seite nicht öffnen, da keine sichere Verbindung zum Server aufgebaut werden konnte.", @"Safari cannot open the page because it could not establish a secure connection to the server.",
                @"Safari kann die Seite nicht öffnen, da die Netzwerkverbindung unterbrochen wurde.", @"Safari cannot open the page because the network connection was lost.",
                @"OK", @"OK", nil];
    }
    NSString *text = [german objectForKey:english];
    return text ? text : english;
}

static id W6Browser(void) {
    return [NSClassFromString(@"BrowserController") sharedBrowserController];
}

static UIScrollView *W6Scroll(void) { return W6Ivar(W6Browser(), "_scrollView"); }

static CGRect W6KeyboardFrame;
static CFMutableArrayRef W6Pages;
static char W6PageKey;
static CADisplayLink *W6Link;
// when a page last moved, was touched or typed into
static CFTimeInterval W6LastBusy;
// looks after a page that rests in place of W6Link, which wakes the app with every frame of the screen however few of them it is asked for
static NSTimer *W6Pulse;

@interface W6SafariPage () <W6PageViewDelegate, W6VideoControllerDelegate, UIActionSheetDelegate, UIAlertViewDelegate, UIDocumentInteractionControllerDelegate> {
    // the tab owns the page, so neither is retained
    id _document;
    id _controller;
    websix_core *_core;
    W6PageView *_view;
    BOOL _shown;
    BOOL _hasScene;
    BOOL _parked;
    BOOL _parking;
    BOOL _dropped;
    // what waits for the core that is being made
    void (^_pending)(void);
    BOOL _creating;
    unsigned _making;
    CFTimeInterval _parkedAt, _hiddenAt;
    CFTimeInterval _triedAt; // large scripts, and the load that got them
    unsigned _triedPage, _passedPage;
    NSString *_passedHost;
    BOOL _unseen, _wasShown;
    CFTimeInterval _lastScene;
    CFTimeInterval _lastPicture;
    // how the page looked when its memory was given up, for the overview of the tabs
    UIImage *_kept;
    CGSize _coreSize;
    float _coreRaster;
    unsigned _fullHeight;
    NSString *_refused; // the address whose certificate the question is about
    int _held; // window.orientation of the page + 1, 0 before the first size
    int _restoreScroll;
    // how far down each page of the tab stood when it was left, and the place in the tab a way back or forward goes to
    NSMutableDictionary *_rows;
    int _row;
    int _goingTo;
    // what the tab was told last
    BOOL _loading;
    BOOL _secure;
    int _state;
    unsigned _navigations;
    NSString *_url;
    NSString *_title;
    // where the list of the core lies in the list of the tab
    unsigned _historySerial;
    int _base;
    int _entries;
    int _current;
    NSString *_entryURL;
    BOOL _pushed;
    BOOL _reportedEmpty;
    int _finding;
    NSString *_findText;
    // questions of the page
    UIAlertView *_alert;
    int _alertKind;
    unsigned _alertID;
    UIActionSheet *_sheet;
    NSString *_sheetLink;
    NSString *_sheetImage;
    W6Sheet *_control;
    W6FilePicker *_picker;
    void (^_giveUpInput)(void); // tells the page that a picker went without an answer
    websix_geolocation_request _place;
    BOOL _placeWaits;
    unsigned _placePage;
    NSMutableDictionary *_players;
    W6VideoController *_video;
    unsigned _leavingVideo;
    W6Location *_location;
    UIDocumentInteractionController *_opener;
    BOOL _popup;
    // only compared with the open tabs, it may be gone
    id _openedFrom;
    BOOL _fetching;
    // the page holds an article, the page is the article alone, or is about to be that
    BOOL _article;
    BOOL _reading;
    // an answer about the page before must not count for this one
    BOOL _extracting;
    unsigned _readerTurn;
}
- (id)initWithDocument:(id)document;
- (void)pumpAtTime:(CFTimeInterval)time;
- (void)layout;
- (void)show;
- (void)hide;
- (BOOL)tryLargeScripts;
- (void)destroyCore;
- (void)drop;
- (void)takeCore:(websix_core *)core;
- (void)wake;
- (void)dismissVideoAnimated:(BOOL)animated;
- (void)finishLoadingFailed:(BOOL)failed;
- (void)tell:(NSString *)message;
- (void)askKind:(int)kind title:(NSString *)title message:(NSString *)message confirm:(NSString *)confirm;
- (void)loadFailed;
- (void)watchQuestions;
- (void)watchControls;
- (void)watchDownloads;
- (void)openFile:(NSString *)path photo:(BOOL)photo;
- (void)updateFind;
- (void)followState;
- (void)loadBegins:(BOOL)reader;
- (void)openPopup:(websix_core *)popup;
- (void)offerHit:(const websix_hit *)hit;
- (void)handleMedia:(const websix_media_request *)request;
- (CGFloat)barsHidden:(BOOL)hidden;
- (BOOL)busy;
@property(nonatomic, retain) NSURL *firstURL;
@end

enum { W6AlertAuth = 1, W6AlertPlace, W6AlertScripts, W6AlertFailure, W6AlertScript, W6AlertCertificate };

#pragma mark large scripts of an empty page

// a page that is empty without its large scripts gets them. the sites are kept with the other data and go with it, and none of a private session is.
// the one that was tried last is on the disk until that went well: when it is still there at the next start ios has ended the app, and from then on
// that site is asked about
static CFTimeInterval W6TriedAt;
static NSString *W6ScriptsFile(void) { return [W6SafariData stringByAppendingPathComponent:@"script-pages.plist"]; }

static NSMutableDictionary *W6Scripts(void) {
    NSMutableDictionary *state = [NSMutableDictionary dictionaryWithContentsOfFile:W6ScriptsFile()];
    if (!state)
        return [NSMutableDictionary dictionary];
    for (NSString *key in @[@"pass", @"ask"]) {
        NSArray *hosts = [state objectForKey:key];
        if (![hosts isKindOfClass:[NSArray class]]) {
            [state removeObjectForKey:key];
            continue;
        }
        NSMutableArray *valid = [NSMutableArray array];
        NSUInteger first = [hosts count] > 200 ? [hosts count] - 200 : 0;
        for (NSUInteger i = first; i < [hosts count]; ++i) {
            NSString *host = [hosts objectAtIndex:i];
            if ([host isKindOfClass:[NSString class]] && [host length] && [host length] <= 253)
                [valid addObject:host];
        }
        [state setObject:valid forKey:key];
    }
    NSString *tried = [state objectForKey:@"tried"];
    if (![tried isKindOfClass:[NSString class]] || ![tried length] || [tried length] > 253)
        [state removeObjectForKey:@"tried"];
    return state;
}

static void W6ScriptsAdd(NSMutableDictionary *state, NSString *host, NSString *list) {
    NSMutableArray *hosts = [NSMutableArray arrayWithArray:[state objectForKey:list]];
    [hosts removeObject:host];
    [hosts addObject:host];
    if ([hosts count] > 200)
        [hosts removeObjectAtIndex:0];
    [state setObject:hosts forKey:list];
}

static void W6ScriptsWentWell(void) {
    if (!W6TriedAt)
        return;
    W6TriedAt = 0;
    NSMutableDictionary *state = W6Scripts();
    [state removeObjectForKey:@"tried"];
    if (![state writeToFile:W6ScriptsFile() atomically:YES])
        NSLog(@"webkit6: could not save large script settings");
}

// not without a question any more
static void W6ScriptsAsk(NSString *host) {
    NSMutableDictionary *state = W6Scripts();
    NSMutableArray *hosts = [NSMutableArray arrayWithArray:[state objectForKey:@"pass"]];
    [hosts removeObject:host];
    [state setObject:hosts forKey:@"pass"];
    [state removeObjectForKey:@"tried"];
    W6ScriptsAdd(state, host, @"ask");
    if (![state writeToFile:W6ScriptsFile() atomically:YES])
        NSLog(@"webkit6: could not save large script settings");
}

static void W6ScriptsOfLastRun(void) {
    NSString *tried = [W6Scripts() objectForKey:@"tried"];
    if (tried)
        W6ScriptsAsk(tried);
    for (NSString *host in [W6Scripts() objectForKey:@"pass"])
        websix_large_scripts_pass_site([host UTF8String]);
}

static void W6ScriptsForget(void) {
    W6TriedAt = 0;
    if (unlink([W6ScriptsFile() fileSystemRepresentation]) && errno != ENOENT)
        NSLog(@"webkit6: could not remove large script settings (%d)", errno);
    websix_large_scripts_pass_site(NULL);
}

#pragma mark the pages of the process

@interface W6SafariLink : NSObject
+ (void)fire:(CADisplayLink *)link;
+ (void)wake;
+ (void)stop;
+ (void)keyboardShown:(NSNotification *)note;
+ (void)keyboardHidden:(NSNotification *)note;
@end

@implementation W6SafariLink
+ (void)stop {
    [W6Pulse invalidate];
    [W6Pulse release];
    W6Pulse = nil;
    W6Link.paused = YES;
}
+ (void)wake {
    if (W6Pulse || W6Link.paused) {
        [self stop];
        W6Link.paused = NO;
    }
    W6Link.frameInterval = 1;
}
+ (void)pulse:(NSTimer *)timer {
    (void)timer;
    if ([self passAtTime:CACurrentMediaTime()])
        [self wake];
}
+ (void)fire:(CADisplayLink *)link {
    BOOL busy = [self passAtTime:link.timestamp];
    CFTimeInterval rests = link.timestamp - W6LastBusy;
    // a page that rests is looked at less often. a finger ends that at once
    if (!busy && rests >= 4) {
        [self stop];
        W6Pulse = [[NSTimer timerWithTimeInterval:1 / 6.0 target:self selector:@selector(pulse:) userInfo:nil repeats:YES] retain];
        [[NSRunLoop mainRunLoop] addTimer:W6Pulse forMode:NSRunLoopCommonModes];
        return;
    }
    NSInteger interval = busy ? 1 : rests < 1 ? 2 : 4;
    if (link.frameInterval != interval)
        link.frameInterval = interval;
}
// one look at all pages, YES while the one that is shown moves
+ (BOOL)passAtTime:(CFTimeInterval)time {
    // what the page before left behind goes a little after the change, the system only warns when it is late
    static CFTimeInterval watched;
    if (time - watched > 1) {
        watched = time;
        if (W6TriedAt)
            [W6SafariPage watchScriptsAtTime:time];
        if (websix_watch_memory())
            [W6SafariPage releaseMemory];
        else
            [W6SafariPage makeRoom];
    }
    W6SafariPage *active = [W6SafariPage activePage];
    NSArray *pages = [W6SafariPage pages];
    // the page that leaves goes first, both use the same scroll view
    for (W6SafariPage *page in pages) {
        if (page != active)
            [page hide];
    }
    [active show];
    // the way the page went and the tiles that came in are one change for the compositor. each used to be handed over on its own
    [CATransaction begin];
    for (W6SafariPage *page in pages)
        [page pumpAtTime:time];
    [CATransaction commit];
    BOOL busy = [active busy];
    if (busy)
        W6LastBusy = time;
    return busy;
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
    if ([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:mode error:&error]) {
        chmod([path fileSystemRepresentation], 0700);
        return YES;
    }
    NSLog(@"webkit6: no folder %@: %@", path, error);
    return NO;
}

static void W6ApplySettings(void) {
    // the switch of Safari for JavaScript counts for this engine too
    id web = [[W6Browser() browserView] webView];
    id preferences = [web respondsToSelector:@selector(preferences)] ? [web preferences] : nil;
    BOOL scripts = preferences ? [preferences isJavaScriptEnabled] : YES;
    [[NSUserDefaults standardUserDefaults] setBool:scripts forKey:@"W6Javascript"];
    [W6Settings applyToCore];
    BOOL private = [W6Browser() privateBrowsingEnabled];
    if ((websix_private_session() != 0) != private) {
        for (W6SafariPage *page in [W6SafariPage pages]) {
            [page drop];
            page.firstURL = nil;
        }
        websix_set_private_session(private);
        if (!private)
            websix_clear_private_session();
    }
}

// left by the loader in Settings when somebody clears the cookies and data of safari there
static BOOL W6ClearAsked(void) {
    return !unlink([[W6SafariData stringByAppendingPathComponent:@"clear"] fileSystemRepresentation]);
}

// before the engine opens its files. later it holds them and clears them itself
static void W6ClearFiles(void) {
    for (NSString *name in [NSArray arrayWithObjects:@"cookies.db", @"cookies.db-shm", @"cookies.db-wal", @"local-storage.txt", @"local-storage.txt.tmp", @"IndexedDB", @"Library", @"Pages", @"Scripts", @"script-pages.plist", nil])
        [[NSFileManager defaultManager] removeItemAtPath:[W6SafariData stringByAppendingPathComponent:name] error:NULL];
}

static void W6StartEngine(void) {
    static BOOL started;
    if (started)
        return;
    started = YES;
    websix_dialogs_enable(1);
    char error[256] = { 0 };
    CGSize glass = [[UIScreen mainScreen] bounds].size;
    websix_set_screen_size((unsigned)MIN(glass.width, glass.height), (unsigned)MAX(glass.width, glass.height));
    if (W6ClearAsked())
        W6ClearFiles();
    if (W6EnsureFolder(W6SafariData) && !websix_set_site_data([W6SafariData fileSystemRepresentation], error, sizeof error))
        NSLog(@"webkit6: cookies are kept in memory only: %s", error);
    W6ScriptsOfLastRun();
    NSString *pages = [W6SafariData stringByAppendingPathComponent:@"Pages"], *scripts = [W6SafariData stringByAppendingPathComponent:@"Scripts"];
    if (W6EnsureFolder(pages) && !websix_set_http_cache([pages fileSystemRepresentation], 64 * 1024 * 1024, error, sizeof error))
        NSLog(@"webkit6: no page cache: %s", error);
    if (W6EnsureFolder(scripts) && !websix_set_bytecode_cache([scripts fileSystemRepresentation], 64 * 1024 * 1024, error, sizeof error))
        NSLog(@"webkit6: no script cache: %s", error);
    w6_warm_start([[W6SafariData stringByAppendingPathComponent:@"warm-pages"] fileSystemRepresentation]);
    // files of the last run were shown and are not needed again
    NSString *files = [W6SafariData stringByAppendingPathComponent:@"Downloads"];
    [[NSFileManager defaultManager] removeItemAtPath:files error:NULL];
    websix_downloads_set_directory([files fileSystemRepresentation]);
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:[W6SafariLink class] selector:@selector(keyboardShown:) name:UIKeyboardWillShowNotification object:nil];
    [center addObserver:[W6SafariLink class] selector:@selector(keyboardShown:) name:UIKeyboardWillChangeFrameNotification object:nil];
    [center addObserver:[W6SafariLink class] selector:@selector(keyboardHidden:) name:UIKeyboardWillHideNotification object:nil];
    W6Link = [[CADisplayLink displayLinkWithTarget:[W6SafariLink class] selector:@selector(fire:)] retain];
    [W6Link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

@implementation W6SafariPage
// a tab that gives its page back before anything came has only this to load
@synthesize firstURL = _firstURL;

+ (NSArray *)pages {
    NSMutableArray *pages = [NSMutableArray array];
    for (CFIndex i = 0; W6Pages && i < CFArrayGetCount(W6Pages); ++i)
        [pages addObject:(id)CFArrayGetValueAtIndex(W6Pages, i)];
    return pages;
}

+ (W6SafariPage *)pageOfDocument:(id)document {
    return document ? objc_getAssociatedObject(document, &W6PageKey) : nil;
}

+ (W6SafariPage *)pageOfController:(id)controller {
    for (CFIndex i = 0; W6Pages && i < CFArrayGetCount(W6Pages); ++i) {
        W6SafariPage *page = (W6SafariPage *)CFArrayGetValueAtIndex(W6Pages, i);
        if (page->_controller == controller)
            return page;
    }
    return nil;
}

+ (W6SafariPage *)activePage {
    return [self pageOfDocument:[[W6Browser() tabController] activeTabDocument]];
}

+ (W6SafariPage *)takeOverDocument:(id)document {
    W6SafariPage *page = [self pageOfDocument:document];
    if (page || !document)
        return page;
    W6StartEngine();
    page = [[W6SafariPage alloc] initWithDocument:document];
    objc_setAssociatedObject(document, &W6PageKey, page, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [page release];
    return page;
}

+ (void)leaveDocument:(id)document {
    W6SafariPage *page = [[self pageOfDocument:document] retain];
    if (!page)
        return;
    [page hide];
    [page destroyCore];
    page->_document = nil;
    page->_controller = nil;
    objc_setAssociatedObject(document, &W6PageKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [page release];
    [W6Browser() updateScrollViewContentSize];
}

+ (BOOL)dropHiddenPages {
    W6SafariPage *active = [self activePage];
    BOOL dropped = NO;
    for (W6SafariPage *page in [self pages]) {
        if (page == active || !page->_core || page->_popup || (active && active->_popup))
            continue;
        [page drop];
        dropped = YES;
    }
    // what a page held is only free after a collection
    if (dropped)
        websix_sweep_memory_async();
    return dropped;
}

// when the scripts do not fit after all the page starts over without them and asks, before ios ends the app
+ (void)watchScriptsAtTime:(CFTimeInterval)time {
    static CFTimeInterval made;
    W6SafariPage *active = [self activePage];
    NSString *host = [W6Scripts() objectForKey:@"tried"];
    // somebody went on to another page, or it runs for a while
    if (!active || active->_triedAt != W6TriedAt || ![host isEqualToString:[active host]] || time - W6TriedAt > 90
        || websix_core_navigations(active->_core) > active->_triedPage) {
        W6ScriptsWentWell();
        return;
    }
    BOOL small = [[NSProcessInfo processInfo] physicalMemory] < 700ULL * 1024 * 1024;
    unsigned left = websix_memory_left_mb();
    if (!websix_memory_at_end()) {
        if (!left || left > (small ? 80 : 110) || (time - made < 3 && !(small && left <= 30)))
            return;
        // a 4S gets this low with many a page that fits: clean up first, and only go when that was not enough
        static CFTimeInterval swept;
        if (small && left > 30 && swept != W6TriedAt) {
            swept = W6TriedAt;
            made = time;
            if (![self dropHiddenPages])
                websix_sweep_memory_async();
            return;
        }
        if (small && left > 50)
            return;
    }
    made = time;
    if ([self dropHiddenPages])
        return;
    W6TriedAt = 0;
    W6ScriptsAsk(host);
    websix_large_scripts_set_site([host UTF8String], 0);
    // the script that runs would go on for seconds and take more
    websix_stop_scripts();
    [active drop];
    websix_sweep_memory_async();
}

+ (void)releaseMemory {
    W6SafariPage *active = [self activePage];
    for (W6SafariPage *page in [self pages]) {
        if (page != active)
            [page drop];
    }
    if (active)
        websix_release_memory_async();
}

// two large pages do not fit side by side: telex.hu that nobody looks at and spiegel.de that loads were 210 MB together, and ios ended the app of a 4S
// at 188. the tab behind goes in time and loads again when somebody comes back to it. a window that somebody signs in with needs the page it came from
+ (void)makeRoom {
    static unsigned most;
    if (!most) {
        unsigned memory = (unsigned)([[NSProcessInfo processInfo] physicalMemory] >> 20);
        most = memory < 700 ? 130 : memory / 3;
    }
    W6SafariPage *active = [self activePage];
    // the new tab can wait for the thread that a page behind it keeps busy, and that one went on to fill the memory: tiktok.com on a 4S
    BOOL waits = active && !active->_core && active->_creating;
    if (!active || (!active->_core && !waits) || [[self pages] count] < 2 || (websix_memory_mb() < most && !websix_memory_tight()))
        return;
    if (waits && websix_core_stalled_ms() > 1000)
        websix_stop_scripts();
    BOOL dropped = NO;
    for (W6SafariPage *page in [self pages]) {
        if (page != active && page->_core && !(active->_popup && active->_openedFrom == page->_document)) {
            [page drop];
            dropped = YES;
        }
    }
    if (dropped)
        websix_sweep_memory_async();
}

+ (void)enterBackground {
    W6ScriptsWentWell();
    [W6SafariLink stop];
    websix_set_background(1);
    if (![[self pages] count])
        return;
    // the flushes wait for the core thread, which may sit in a script: not on the main thread, which has to answer the system in time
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
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        w6_warm_save();
        websix_flush_http_cache();
        websix_flush_bytecode_cache();
        websix_flush_site_data();
        dispatch_async(dispatch_get_main_queue(), finish);
    });
}

+ (void)leaveBackground {
    [self settingsChanged];
    websix_set_background(0);
    if (W6Link && W6ClearAsked()) {
        websix_clear_site_data();
        websix_clear_http_cache();
        websix_clear_bytecode_cache();
        W6ScriptsForget();
    }
    [W6SafariLink wake];
}

+ (void)settingsChanged {
    if (!W6Link)
        return;
    W6SafariReloadSettings();
    W6ApplySettings();
}

- (id)initWithDocument:(id)document {
    self = [super init];
    if (!self)
        return nil;
    _document = document;
    _controller = W6Ivar(document, "_loadingController");
    if (!W6Pages)
        W6Pages = CFArrayCreateMutable(NULL, 0, NULL);
    CFArrayAppendValue(W6Pages, self);
    _view = [[W6PageView alloc] initWithFrame:CGRectMake(0, 0, 320, 320)];
    _view.delegate = self;
    _goingTo = -1;
    return self;
}

- (void)dealloc {
    [self hide];
    [self destroyCore];
    CFIndex index = CFArrayGetFirstIndexOfValue(W6Pages, CFRangeMake(0, CFArrayGetCount(W6Pages)), self);
    if (index != kCFNotFound)
        CFArrayRemoveValueAtIndex(W6Pages, index);
    _view.delegate = nil;
    [_view release];
    [_firstURL release];
    [_url release];
    [_title release];
    [_entryURL release];
    [_kept release];
    [_rows release];
    [_findText release];
    [_refused release];
    [_passedHost release];
    [_sheetLink release];
    [_sheetImage release];
    [_giveUpInput release];
    _opener.delegate = nil;
    [_opener release];
    [super dealloc];
}

#pragma mark the core

- (NSArray *)itemsOfListWithCurrent:(int *)current {
    *current = -1;
    W6WebLock();
    id list = [[[_document browserView] webView] backForwardList];
    if (![list currentItem])
        return [NSArray array];
    int back = [list backListCount], forward = [list forwardListCount];
    NSMutableArray *items = [NSMutableArray array];
    for (int i = -back; i <= forward; ++i) {
        id item = [list itemAtIndex:i];
        if (!item)
            continue;
        if (i == 0)
            *current = (int)[items count];
        [items addObject:item];
    }
    return items;
}

// the list of the tab goes into the new core, so back and forward work in it from the start
- (void)seedHistory {
    int current;
    NSArray *items = [self itemsOfListWithCurrent:&current];
    [_entryURL release];
    _entryURL = nil;
    _entries = 0;
    _current = 0;
    _base = current + 1;
    if (current < 0 || !W6SafariHandlesURL([NSURL URLWithString:[[items objectAtIndex:current] URLString]]))
        return;
    int first = current, last = current;
    while (first > 0 && current - first < W6SeedLimit / 2 && W6SafariHandlesURL([NSURL URLWithString:[[items objectAtIndex:first - 1] URLString]]))
        --first;
    while (last + 1 < (int)[items count] && last - current < W6SeedLimit / 2 && W6SafariHandlesURL([NSURL URLWithString:[[items objectAtIndex:last + 1] URLString]]))
        ++last;
    const char *urls[W6SeedLimit + 2];
    int count = 0;
    for (int i = first; i <= last; ++i)
        urls[count++] = [[[items objectAtIndex:i] URLString] UTF8String];
    websix_core_seed_history(_core, urls, count, current - first);
    _base = first;
    _entries = count;
    _current = current - first;
}

// the core thread may be busy with another page, so the core is made in the background and the work runs when it is there
- (void)withCore:(void (^)(void))work {
    if (_core) {
        work();
        return;
    }
    // a switch to private browsing lets go of every page, so it comes before this one waits
    W6ApplySettings();
    [_pending release];
    _pending = [work copy];
    if (_creating)
        return;
    _creating = YES;
    unsigned making = ++_making;
    NSString *fonts = [W6SafariResources stringByAppendingPathComponent:@"fonts"], *roots = [W6Certificates rootsPath];
    // __block is not retained: the thread behind would otherwise be the last to let go of the page, and views only go on the main thread
    __block W6SafariPage *page = [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_HIGH, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        char error[256] = { 0 };
        websix_core *core = websix_core_create([fonts fileSystemRepresentation], [roots fileSystemRepresentation], error, sizeof error);
        if (!core)
            NSLog(@"webkit6: no core: %s", error);
        dispatch_async(dispatch_get_main_queue(), ^{
            // made before private browsing was switched: it has the wrong cookies
            if (making == page->_making)
                [page coreMade:core];
            else
                websix_core_destroy_async(core);
            [page release];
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
            [self finishLoadingFailed:YES];
        return;
    }
    // the tab was closed or got a page of its own meanwhile
    if (!work || _core) {
        websix_core_destroy_async(core);
        return;
    }
    [self takeCore:core];
    work();
}

- (void)takeCore:(websix_core *)core {
    _core = core;
    _parked = _parking = _dropped = NO;
    // a new tab slides in before it is shown, it does not rest yet
    _parkedAt = _hiddenAt = CACurrentMediaTime();
    _unseen = _wasShown = NO;
    _hasScene = NO;
    _state = WEBSIX_LOAD_IDLE;
    _historySerial = websix_core_history_serial(core);
    _row = 0;
    _coreSize = CGSizeZero;
    _fullHeight = 0;
    _view.core = _core;
    [self seedHistory];
    [self layout];
}

// the page waits for an answer to all it asked, a tab that is hidden meanwhile could not rest otherwise
- (void)closeQuestions {
    websix_core_drop_dialog(_core);
    if (_alert && _alertKind == W6AlertAuth)
        websix_core_auth_respond(_core, _alertID, NULL, NULL);
    // a no would be kept for the site, so it is asked again when the tab is back
    if (_alert && _alertKind == W6AlertPlace) {
        _placeWaits = YES;
        _placePage = websix_core_navigations(_core);
    }
    if (_giveUpInput) {
        _giveUpInput();
        [self inputDone];
    }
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

- (void)giveUpInputWith:(void (^)(void))work {
    [self inputDone];
    _giveUpInput = [work copy];
}
- (void)inputDone {
    [_giveUpInput release];
    _giveUpInput = nil;
}

- (void)destroyCore {
    if (_creating) {
        ++_making;
        _creating = NO;
    }
    if (_pending) {
        [_pending release];
        _pending = nil;
        if (_loading)
            [self finishLoadingFailed:NO];
    }
    if (!_core)
        return;
    [self closeQuestions];
    [self dismissVideoAnimated:NO];
    [_location detachCore:_core];
    [_location release];
    _location = nil;
    [_view stopFling];
    // a page that comes back is loaded again and goes to where it stood
    if (!_restoreScroll)
        _restoreScroll = websix_core_scroll_y(_core);
    [self keepRow:_restoreScroll];
    for (W6MediaPlayer *player in [_players allValues])
        [player shutDown];
    [_players release];
    _players = nil;
    [_view clearFrame];
    _view.core = NULL;
    websix_core *core = _core;
    _core = NULL;
    _hasScene = NO;
    _passedPage = 0;
    ++_readerTurn;
    _extracting = _reading = _article = NO;
    _navigations = 0;
    _finding = 0;
    _view.selectionHidden = NO;
    _placeWaits = NO;
    if (_loading)
        [self finishLoadingFailed:NO];
    websix_core_destroy_async(core);
}

// the tab gives its page back. safari does not notice, so it is loaded again when the tab is seen
- (void)drop {
    if (!_core && !_pending)
        return;
    _dropped = YES;
    CGSize page = _view.bounds.size;
    UIImage *picture = page.width > 0 ? [self pictureOfSize:CGSizeMake(160, floorf(160 * page.height / page.width))] : nil;
    if (picture) {
        [_kept release];
        _kept = [picture retain];
    }
    [self destroyCore];
}

- (BOOL)isShown { return _shown && _core; }

- (websix_core *)core { return _core; }
- (NSString *)host { return _url ? [[NSURL URLWithString:_url] host] : nil; }

#pragma mark loading

- (void)tellLoading:(NSURL *)url {
    W6SetFlag(_controller, "_loadEndedWithError", NO);
    if (url)
        [_controller setURL:url];
    if (_loading)
        return;
    _loading = YES;
    _reportedEmpty = NO;
    W6SetFlag(_controller, "_loading", YES);
    [_controller setEstimatedProgress:0.05f];
    [_document browserLoadingControllerDidStartLoading:_controller];
}

- (void)finishLoadingFailed:(BOOL)failed {
    if (!_dropped)
        self.firstURL = nil;
    _loading = NO;
    W6SetFlag(_controller, "_loading", NO);
    W6SetFlag(_controller, "_loadEndedWithError", failed);
    if (!failed)
        W6SetIvar(_controller, "_lastSuccessfulURLString", _url);
    [_controller setEstimatedProgress:0];
    [_controller _updateURLString];
    [self showProgress:0];
    NSError *error = failed ? [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorUnknown userInfo:nil] : nil;
    [_document browserLoadingController:_controller didFinishLoadingWithError:error dataSource:nil];
    // without a title nothing changed for Safari and the bar would stay at "Loading"
    if (failed)
        [_document browserLoadingControllerDidUpdateTitle:_controller];
}

// the bar of Safari waits for tiles of the web view, which is empty
- (void)showProgress:(float)progress {
    if (_shown)
        [W6Browser() setProgress:progress forceUpdate:NO];
}

- (void)loadURL:(NSURL *)url {
    _restoreScroll = 0;
    _goingTo = -1;
    self.firstURL = _entries ? nil : url;
    [self tellLoading:url];
    [self withCore:^{
        [self wake];
        char error[256] = { 0 };
        if (!websix_core_load(_core, [[url absoluteString] UTF8String], error, sizeof error)) {
            [self finishLoadingFailed:YES];
            [self tell:W6TCore([NSString stringWithUTF8String:error])];
        }
    }];
}

- (void)goToItem:(id)item {
    int current;
    NSArray *items = [self itemsOfListWithCurrent:&current];
    NSUInteger index = [items indexOfObjectIdenticalTo:item];
    if (index == NSNotFound)
        return;
    // a flick of this page would count as one of the next and lose the place there
    [_view stopFling];
    int entry = (int)index - _base;
    BOOL reachable = _core && entry >= 0 && entry < _entries;
    if (!reachable) {
        int scroll = _core ? 0 : _restoreScroll;
        [self destroyCore];
        _restoreScroll = (int)index == current && scroll ? scroll : [self rowAt:(int)index url:[item URLString]];
        _goingTo = -1;
        W6WebLock();
        [[[[_document browserView] webView] backForwardList] goToItem:item];
    } else
        _goingTo = (int)index;
    [self tellLoading:[NSURL URLWithString:[item URLString]]];
    [self withCore:^{
        [self wake];
        websix_core_go(_core, reachable ? entry - _current : 0);
        [self loadBegins:NO];
    }];
}

- (void)reload {
    if (_pending)
        return;
    if (!_core) {
        int current;
        NSArray *items = [self itemsOfListWithCurrent:&current];
        if (current >= 0)
            [self goToItem:[items objectAtIndex:current]];
        else if (_firstURL)
            [self loadURL:[[_firstURL retain] autorelease]];
        return;
    }
    [self wake];
    if (websix_core_reload(_core))
        [self tellLoading:nil];
}

- (void)stop {
    self.firstURL = nil;
    if (_core)
        websix_core_stop(_core);
    else
        [self destroyCore];
}

- (void)runBookmarklet:(NSString *)source {
    if (!_core)
        return;
    websix_core *core = _core;
    __block W6SafariPage *page = [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        free(websix_core_run_script(core, [source UTF8String]));
        dispatch_async(dispatch_get_main_queue(), ^{ [page release]; });
    });
}

- (BOOL)isSecure { return _core && websix_core_is_secure(_core); }

#pragma mark the list of the tab

- (id)itemWithURL:(NSString *)url title:(NSString *)title {
    id item = [[[NSClassFromString(@"WebHistoryItem") alloc] initWithURLString:url title:title ? title : @"" lastVisitedTimeInterval:[NSDate timeIntervalSinceReferenceDate]] autorelease];
    return item;
}

// the address goes with the place, the list may have moved on
- (NSString *)rowKeyAt:(int)place url:(NSString *)url { return [NSString stringWithFormat:@"%d %@", place, url]; }

- (int)rowAt:(int)place url:(NSString *)url { return [[_rows objectForKey:[self rowKeyAt:place url:url]] intValue]; }

- (void)keepRow:(int)row {
    if (!_entries || !_entryURL)
        return;
    if (!_rows)
        _rows = [[NSMutableDictionary alloc] init];
    if ([_rows count] >= 100)
        [_rows removeObjectForKey:[[_rows keyEnumerator] nextObject]];
    [_rows setObject:[NSNumber numberWithInt:row] forKey:[self rowKeyAt:_base + _current url:_entryURL]];
}

// the list of the core is copied into the list of the web view, which Safari saves and shows
- (void)syncHistory {
    // read before the serial, so it is never the row of the page after
    int row = websix_core_scroll_y(_core);
    unsigned serial = websix_core_history_serial(_core);
    const char *text = _state == WEBSIX_LOAD_COMPLETE ? websix_core_url(_core) : NULL;
    // a page that changes its address by script does it in the entry it stands on
    BOOL moved = text && *text && _entries && !(_entryURL && !strcmp(text, [_entryURL UTF8String]));
    if (serial == _historySerial)
        _row = row;
    if (serial == _historySerial && !moved)
        return;
    BOOL committed = serial != _historySerial;
    _historySerial = serial;
    static char *buffer;
    static const size_t capacity = 33 * 4096;
    if (!buffer && !(buffer = malloc(capacity)))
        return;
    int entry = 0;
    int count = websix_core_history(_core, buffer, capacity, &entry);
    if (count <= 0 || entry >= count)
        return;
    NSMutableArray *urls = [NSMutableArray array];
    const char *next = buffer;
    for (int i = 0; i < count; ++i, next += strlen(next) + 1) {
        NSString *url = [NSString stringWithUTF8String:next];
        [urls addObject:url ? url : @"about:blank"];
    }
    if (text && *text) {
        NSString *now = [NSString stringWithUTF8String:text];
        if (now)
            [urls replaceObjectAtIndex:entry withObject:now];
    }
    if (committed && _entries && entry != _current) {
        // a page that was left before it got to its place keeps that place
        [self keepRow:_restoreScroll ? _restoreScroll : _row];
        // only a way back ends at a lower place, a new page and a way forward both go up
        BOOL known = entry < _current || _goingTo == _base + entry;
        _restoreScroll = known ? [self rowAt:_base + entry url:[urls objectAtIndex:entry]] : 0;
    }
    // the core knows only a part of a long list, its end is not the end of the list
    BOOL arrived = _goingTo == _base + entry;
    // a reload or a failed load keeps the current entry
    BOOL stayed = entry == _current && count == _entries;
    if (committed)
        _goingTo = -1;
    [_entryURL release];
    _entryURL = [[urls objectAtIndex:entry] retain];
    _entries = count;
    _current = entry;
    int current;
    NSArray *items = [self itemsOfListWithCurrent:&current];
    id list = [[[_document browserView] webView] backForwardList];
    if (!list)
        return;
    if (_base > (int)[items count])
        _base = (int)[items count];
    int same = 0;
    while (same < count && _base + same < (int)[items count] && [[[items objectAtIndex:_base + same] URLString] isEqualToString:[urls objectAtIndex:same]])
        ++same;
    id target = nil;
    if (same == count) {
        target = [items objectAtIndex:_base + entry];
        // a new page ends the way forward, also when it is the one that was there
        if (committed && !arrived && !stayed && !websix_core_can_go_forward(_core)) {
            for (NSUInteger i = _base + count; i < [items count]; ++i)
                [list removeItem:[items objectAtIndex:i]];
        }
    } else {
        int keep = _base + same;
        id dropped = nil;
        if (keep > 0)
            [list goToItem:[items objectAtIndex:keep - 1]];
        else if ([items count]) {
            dropped = [items objectAtIndex:0];
            [list goToItem:dropped];
        }
        if (entry < same)
            target = [items objectAtIndex:_base + entry];
        for (int i = same; i < count; ++i) {
            NSString *url = [urls objectAtIndex:i], *title = nil;
            for (id item in items) {
                if ([[item URLString] isEqualToString:url])
                    title = [item title];
            }
            id item = [self itemWithURL:url title:title];
            [list addItem:item];
            if (i == entry)
                target = item;
        }
        if (dropped)
            [list removeItem:dropped];
    }
    if (target && [list currentItem] != target)
        [list goToItem:target];
    [_controller _updateBackForward];
    if (committed && _shown && !_restoreScroll && !websix_core_scroll_y(_core)) {
        // a new page starts at its top with the address over it
        UIScrollView *scroll = W6Scroll();
        if (scroll.contentOffset.y != [self barsHidden:NO])
            [scroll setContentOffset:CGPointMake(0, [self barsHidden:NO])];
    }
}

- (void)recordVisits {
    websix_record visit;
    while (websix_core_take_visit(_core, &visit)) {
        NSURL *url = [NSURL URLWithString:[NSString stringWithUTF8String:visit.url]];
        NSString *title = [NSString stringWithUTF8String:visit.title];
        W6WebLock();
        id item = [[[[_document browserView] webView] backForwardList] currentItem];
        if ([title length] && [item respondsToSelector:@selector(_setTitle:)])
            [item _setTitle:title];
        id history = websix_private_session() ? nil : [NSClassFromString(@"WebHistory") optionalSharedHistory];
        if (url && [history respondsToSelector:@selector(_visitedURL:withTitle:method:wasFailure:increaseVisitCount:)])
            [history _visitedURL:url withTitle:title ? title : @"" method:@"GET" wasFailure:NO increaseVisitCount:YES];
    }
}

#pragma mark the place in the window

// how far the scroll view of Safari stands when the address is shown, or gone
- (CGFloat)barsHidden:(BOOL)hidden {
    id browser = W6Browser();
    CGFloat top = [browser contentFrameInScrollView].origin.y;
    if (hidden)
        return top;
    return [browser interfaceFillsScreen] ? MIN(top, [browser minimumVerticalContentOffset]) : 0;
}

- (void)tellHeld {
    int held = W6PageDegrees() + 1;
    if (held == _held)
        return;
    _held = held;
    websix_core_set_orientation(_core, held - 1);
}

- (void)layout {
    UIScrollView *scroll = W6Scroll();
    CGSize size = scroll.bounds.size;
    if (!_core || size.width < 1 || size.height < 1)
        return;
    CGFloat top = [W6Browser() contentFrameInScrollView].origin.y;
    CGRect frame = CGRectMake(0, top, size.width, size.height);
    BOOL turned = fabs(_view.frame.size.width - size.width) >= 1;
    if (!CGRectEqualToRect(_view.frame, frame)) {
        // another width replaces the surfaces, so old pixels must go
        if (turned)
            [_view clearFrame];
        _view.frame = frame;
        if (_shown)
            [W6Browser() updateScrollViewContentSize];
    }
    // while the address covers a part of the page it is that much lower, so what it pins to its lower edge is seen. it gets its full height
    // as soon as the address moves, before the space under it comes into sight
    CGFloat covered = MAX((CGFloat)0, top - scroll.contentOffset.y);
    BOOL moving = covered > 0.5f && covered < top - [self barsHidden:NO] - 0.5f;
    CGFloat height = size.height - (moving ? 0 : covered);
    if (_fullHeight != (unsigned)size.height) {
        _fullHeight = (unsigned)size.height;
        websix_core_set_full_height(_core, _fullHeight);
    }
    BOOL typing = [_view isFirstResponder];
    if (typing && !CGRectIsEmpty(W6KeyboardFrame) && scroll.window) {
        CGRect keys = [scroll.superview convertRect:[scroll.window convertRect:W6KeyboardFrame fromWindow:nil] fromView:nil];
        height -= MAX((CGFloat)0, CGRectGetMaxY(scroll.frame) - CGRectGetMinY(keys));
    }
    height = MAX((CGFloat)80, floorf(height));
    float raster = _view.rasterFactor;
    BOOL first = _coreSize.width < 1;
    if (!first && fabs(_coreSize.width - size.width) < 1 && fabs(_coreSize.height - height) < 1 && raster == _coreRaster) {
        [self tellHeld];
        return;
    }
    // it gets lower only when the finger let go
    if (!first && !turned && raster == _coreRaster && height < _coreSize.height && _view.active)
        return;
    _coreSize = CGSizeMake(size.width, height);
    _coreRaster = raster;
    float scale = _view.contentScaleFactor;
    websix_core_resize_display(_core, (unsigned)size.width, (unsigned)height, scale, scale * raster);
    [self tellHeld];
    if (typing)
        websix_core_reveal_input(_core);
}

- (void)show {
    if (_dropped && !_core) {
        _dropped = NO;
        if (!_pending)
            [self reload];
    }
    if (!_core)
        return;
    UIScrollView *scroll = W6Scroll();
    UIView *old = [_document browserView];
    if (!_shown || _view.superview != scroll) {
        _shown = _wasShown = YES;
        // another tab may have turned the phone since
        _held = 0;
        [self wake];
        if (_unseen) {
            _unseen = NO;
            websix_core_set_visible(_core, 1);
        }
        [scroll addSubview:_view];
        [W6Browser() updateScrollViewContentSize];
        if (_loading)
            [self showProgress:websix_core_progress(_core)];
    }
    // the page moves by itself, the scroll view only carries the address
    if (scroll.panGestureRecognizer.enabled)
        scroll.panGestureRecognizer.enabled = NO;
    if ([scroll respondsToSelector:@selector(pinchGestureRecognizer)] && scroll.pinchGestureRecognizer.enabled)
        scroll.pinchGestureRecognizer.enabled = NO;
    if (!old.hidden)
        old.hidden = YES;
}

- (void)hide {
    if (!_shown)
        return;
    if (W6TriedAt && _triedAt == W6TriedAt)
        W6ScriptsWentWell();
    _shown = NO;
    _parkedAt = _hiddenAt = CACurrentMediaTime();
    [_view stopFling];
    if ([_view isFirstResponder])
        [_view resignFirstResponder];
    [_view removeFromSuperview];
    [self closeQuestions];
    UIScrollView *scroll = W6Scroll();
    scroll.panGestureRecognizer.enabled = YES;
    if ([scroll respondsToSelector:@selector(pinchGestureRecognizer)])
        scroll.pinchGestureRecognizer.enabled = YES;
    [(UIView *)[_document browserView] setHidden:NO];
}

- (void)wake {
    if ((!_parked && !_parking) || !_core)
        return;
    _parked = _parking = NO;
    websix_core_unpark(_core);
}

- (void)tryToPark:(CFTimeInterval)time {
    if (time - _parkedAt < 1)
        return;
    _parkedAt = time;
    if (!_unseen && !_popup) {
        _unseen = YES;
        websix_core_set_visible(_core, 0);
    }
    websix_load_state state = websix_core_state(_core);
    // one that was left while it loads gets a moment, one that was opened behind the page time to finish
    BOOL small = [[NSProcessInfo processInfo] physicalMemory] < 700ULL * 1024 * 1024;
    // what is not in the list of the tab yet could not be loaded again
    BOOL known = _entries && [_entryURL isEqualToString:_url];
    if (state == WEBSIX_LOAD_LOADING && !_popup && known && time - _hiddenAt > (!_wasShown ? 60 : small ? 12 : 25)) {
        [self drop];
        return;
    }
    if (state == WEBSIX_LOAD_LOADING || (_popup && state == WEBSIX_LOAD_IDLE))
        return;
    _parking = YES;
    websix_core_park(_core);
}

// a tab that is not seen rests, and the oldest ones give their memory back: a phone with 512 MB keeps one besides the open page
- (void)parkAtTime:(CFTimeInterval)time {
    if (_parked)
        return;
    if (!_parking) {
        [self tryToPark:time];
        return;
    }
    int parked = websix_core_parked(_core);
    if (!parked)
        return;
    _parking = NO;
    _parked = parked > 0;
    if (!_parked) {
        [self drop];
        return;
    }
    NSUInteger limit = [[NSProcessInfo processInfo] physicalMemory] > 700ULL * 1024 * 1024 ? 2 : 1, count = 0;
    W6SafariPage *oldest = nil;
    for (W6SafariPage *page in [W6SafariPage pages]) {
        if (!page->_core || page->_shown)
            continue;
        ++count;
        if (!oldest || page->_parkedAt < oldest->_parkedAt)
            oldest = page;
    }
    if (count > limit)
        [oldest drop];
}

- (BOOL)busy {
    if (!_core)
        return NO;
    return CACurrentMediaTime() - _lastScene < 0.2 || _view.active || _state == WEBSIX_LOAD_LOADING || websix_core_painting(_core);
}

// the core takes a long way in pieces
- (void)scrollTo:(int)row {
    for (int left = row - websix_core_scroll_y(_core), moved; left; left -= moved) {
        if (!(moved = websix_core_scroll(_core, left)))
            break;
    }
}

- (BOOL)canScrollToTop {
    return websix_core_scroll_y(_core) > 0 || [_view screenPointForViewportPoint:CGPointZero].y < 0;
}

- (void)scrollToTop {
    [_view stopFling];
    [_view alignZoomToTop];
    // the way back to an old place ends here too
    _restoreScroll = 0;
    if (_core)
        [self scrollTo:0];
    [_view syncScrollOffset];
    [W6Scroll() setContentOffset:CGPointMake(0, [self barsHidden:NO]) animated:YES];
}

- (UIImage *)pictureOfSize:(CGSize)size {
    CGSize page = _view.bounds.size;
    BOOL kept = (!_core || !_hasScene) && _kept;
    if ((!kept && (!_core || !_hasScene)) || size.width < 1 || size.height < 1 || page.width < 1)
        return nil;
    UIGraphicsBeginImageContextWithOptions(size, YES, 0);
    CGContextRef context = UIGraphicsGetCurrentContext();
    if (!context)
        return nil;
    [_view.backgroundColor setFill];
    CGContextFillRect(context, CGRectMake(0, 0, size.width, size.height));
    if (kept) {
        [_kept drawInRect:CGRectMake(0, 0, size.width, size.width * _kept.size.height / _kept.size.width)];
        UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
        UIGraphicsEndImageContext();
        return image;
    }
    CGContextScaleCTM(context, size.width / page.width, size.width / page.width);
    // the pieces of the page meet without lines between them
    CGContextSetShouldAntialias(context, NO);
    W6RenderLayer(_view.layer, context);
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return image;
}

#pragma mark every frame

- (void)pumpAtTime:(CFTimeInterval)time {
    if (!_core)
        return;
    if (!_shown) {
        // nobody sees its question, and the script that asks holds up the other tabs
        websix_core_drop_dialog(_core);
        [self parkAtTime:time];
    }
    if (!_core || _parked)
        return;
    [[self retain] autorelease];
    if (_shown) {
        [self layout];
        [self watchQuestions];
        if (!_core)
            return;
        [_view advanceFlingAtTime:time];
        [_view updateInput];
    }
    websix_media_request media;
    while (websix_core_take_media(_core, &media))
        [self handleMedia:&media];
    websix_scene *scene = websix_core_take_scene(_core);
    if (scene) {
        _lastScene = time;
        _hasScene = YES;
        [_kept release];
        _kept = nil;
        [_view showScene:scene];
        websix_scene_release(scene);
    } else if (_shown)
        [_view syncScrollOffset];
    [_view showMediaPlayers:[_players allValues] excluding:_video ? _video.mediaID : _leavingVideo];
    if (_shown)
        [_view updateSelection];
    [self followState];
    if (!_core)
        return;
    [self updateFind];
    [self watchDownloads];
    if (_popup && websix_core_close_requested(_core)) {
        id document = _document;
        id tabs = [W6Browser() tabController];
        // the way back to the page that opened the window, not to the overview
        if (_shown && [[tabs tabDocuments] indexOfObjectIdenticalTo:_openedFrom] != NSNotFound)
            [tabs setActiveTabDocument:_openedFrom animated:NO];
        [tabs closeTabDocument:document animated:NO];
    }
}

- (void)loadBegins:(BOOL)reader {
    _state = WEBSIX_LOAD_LOADING;
    [_view resetZoom];
    ++_readerTurn;
    _reading = reader;
    _extracting = _article = NO;
}

- (void)followState {
    websix_load_state state = websix_core_state(_core);
    const char *url = websix_core_url(_core), *title = websix_core_title(_core);
    if (url && *url && !(_url && !strcmp(url, [_url UTF8String]))) {
        NSString *text = [NSString stringWithUTF8String:url];
        if (text) {
            [_url release];
            _url = [text retain];
            [_controller setURL:[NSURL URLWithString:text]];
        }
    }
    // Safari empties the names of a new tab once more while it slides in
    if (_popup && _url && [_controller respondsToSelector:@selector(URL)] && ![_controller URL]) {
        [_controller setURL:[NSURL URLWithString:_url]];
        if ([_title length])
            [_controller setTitle:_title];
    }
    if (!title)
        title = "";
    if (!_title || strcmp(title, [_title UTF8String])) {
        NSString *text = [NSString stringWithUTF8String:title];
        // an empty title while a page loads keeps the old one on the bar
        if (text && ([text length] || state != WEBSIX_LOAD_LOADING)) {
            [_title release];
            _title = [text retain];
            [_controller setTitle:text];
        }
    }
    // a resting page is looked at six times a second, a quick load can begin and end in between
    unsigned navigations = websix_core_navigations(_core);
    if (navigations != _navigations && _state != WEBSIX_LOAD_LOADING && state != WEBSIX_LOAD_LOADING)
        [self loadBegins:NO];
    _navigations = navigations;
    int before = _state;
    _state = state;
    [self syncHistory];
    if (state == WEBSIX_LOAD_LOADING) {
        [self tellLoading:nil];
        if (before != WEBSIX_LOAD_LOADING)
            [self loadBegins:NO];
        float progress = websix_core_progress(_core);
        [_controller setEstimatedProgress:progress];
        [self showProgress:progress];
    } else if (_loading) {
        if (state == WEBSIX_LOAD_FAILED)
            [self loadFailed];
        else
            [self finishLoadingFailed:NO];
    }
    if (!_core)
        return;
    if (before == WEBSIX_LOAD_LOADING && state == WEBSIX_LOAD_COMPLETE)
        [self lookForArticle];
    [self recordVisits];
    [self watchPassedSite];
    BOOL secure = websix_core_is_secure(_core);
    if (secure != _secure) {
        _secure = secure;
        [_document browserLoadingControllerDidUpdateSecurity:_controller];
    }
    [self restorePlace];
    // told once, a page that stays white looks like a fault otherwise
    if (_shown && !_reportedEmpty && !_alert && state == WEBSIX_LOAD_COMPLETE && ![W6Settings largeScripts] && websix_core_empty_page(_core)) {
        _reportedEmpty = YES;
        // a 4S may close over them, who is there already can say it
        BOOL ask = websix_core_empty_page(_core) == 2 && [[NSProcessInfo processInfo] physicalMemory] < 700ULL * 1024 * 1024;
        if (!ask && [self tryLargeScripts])
            return;
        [self askKind:W6AlertScripts title:[self host] message:W6SafariText(@"This page stays empty without its large scripts. They need a lot of memory and make the iPhone slow.")
              confirm:W6SafariText(@"Allow")];
    }
}

#pragma mark the reader

- (void)showReaderButton {
    if ([W6SafariPage activePage] != self)
        return;
    id bar = W6Ivar(W6Browser(), "_addressView");
    [bar layoutReaderButton];
    [(id)[bar readerButton] setHideShowImage:_reading];
}

// paragraphs of some length, as Readability counts them. the front page of a paper has many short ones and is no article
- (void)lookForArticle {
    if (_reading) {
        _article = YES;
        [self showReaderButton];
        return;
    }
    websix_core *core = _core;
    unsigned turn = _readerTurn;
    __block W6SafariPage *page = [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0), ^{
        char *answer = websix_core_run_script(core, "(function(){var s=0,n=0,p=document.querySelectorAll('p,pre'),i,l;for(i=0;i<p.length&&i<400;i++){"
            "if(!p[i].offsetParent||p[i].closest('li,footer,nav,aside'))continue;l=p[i].textContent.trim().length;if(l>=140){s+=Math.sqrt(l-140);n++}}"
            "return location.pathname.length>1&&n>1&&s>20?'yes':'no'})()");
        BOOL found = answer && !strcmp(answer, "yes");
        free(answer);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (found && turn == page->_readerTurn && core == page->_core && page->_state == WEBSIX_LOAD_COMPLETE) {
                page->_article = YES;
                [page showReaderButton];
            }
            [page release];
        });
    });
}

- (BOOL)hasArticle { return _article; }

- (void)toggleReader {
    if (!_core || _extracting || _loading || _state == WEBSIX_LOAD_LOADING)
        return;
    if (_reading) {
        // the page itself is the entry before, with the place it stood at
        websix_core_go(_core, -1);
        [self loadBegins:NO];
        return;
    }
    websix_core *core = _core;
    NSString *address = [[_url copy] autorelease];
    unsigned turn = _readerTurn;
    _extracting = YES;
    __block W6SafariPage *page = [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        char *html = websix_core_reader_page(core, "{\"theme\":\"light\",\"accent\":\"#2a5db0\",\"fontPercent\":100}");
        dispatch_async(dispatch_get_main_queue(), ^{
            if (turn == page->_readerTurn && core == page->_core) {
                page->_extracting = NO;
                // the address can change without a load
                if ([address isEqualToString:page->_url]) {
                    if (html && websix_core_load_html(core, html, strlen(html), [address UTF8String]))
                        [page loadBegins:YES];
                    else {
                        page->_article = NO;
                        [page showReaderButton];
                    }
                }
            }
            free(html);
            [page release];
        });
    });
}

// as soon as the page is long enough, or has all it gets. a finger on the page ends the wait
- (void)restorePlace {
    if (!_restoreScroll)
        return;
    if (_view.active || _state == WEBSIX_LOAD_FAILED) {
        _restoreScroll = 0;
        return;
    }
    int top, bottom;
    websix_core_scroll_range(_core, &top, &bottom);
    if (bottom < _restoreScroll && _state != WEBSIX_LOAD_COMPLETE)
        return;
    [self scrollTo:_restoreScroll];
    _row = websix_core_scroll_y(_core);
    _restoreScroll = 0;
    if (_shown)
        [W6Scroll() setContentOffset:CGPointMake(0, [self barsHidden:YES])];
}

- (void)loadFailed {
    const char *status = websix_core_status(_core);
    NSString *text = W6TCore([NSString stringWithUTF8String:status ? status : ""]);
    // an address without its www or com is tried in the ways Safari has for it
    NSArray *others = [[W6Ivar(_controller, "_fallbackURLs") retain] autorelease];
    if ([others count]) {
        [_controller _tryMultipleURLs:others forWebClip:nil];
        return;
    }
    [self finishLoadingFailed:YES];
    switch (websix_core_page_error(_core)) {
    case WEBSIX_PAGE_ERROR_CERTIFICATE:
        [self askAboutCertificate:[NSString stringWithUTF8String:websix_core_refused_address(_core)]];
        return;
    case WEBSIX_PAGE_ERROR_DNS: text = W6SafariText(@"Safari cannot open the page because the server cannot be found."); break;
    case WEBSIX_PAGE_ERROR_CONNECTION: text = W6SafariText(@"Safari cannot open the page because it could not connect to the server."); break;
    case WEBSIX_PAGE_ERROR_TIMEOUT: text = W6SafariText(@"Safari could not open the page because the server stopped responding."); break;
    case WEBSIX_PAGE_ERROR_TLS: text = W6SafariText(@"Safari cannot open the page because it could not establish a secure connection to the server."); break;
    case WEBSIX_PAGE_ERROR_INTERRUPTED: text = W6SafariText(@"Safari cannot open the page because the network connection was lost."); break;
    default: break;
    }
    [self tell:text];
}

// a router or a disk at home has a certificate of its own making
- (void)askAboutCertificate:(NSString *)address {
    NSString *host = [[NSURL URLWithString:address] host];
    if (_alert || !_shown || !host)
        return;
    [_refused release];
    _refused = [address copy];
    [self askKind:W6AlertCertificate title:W6SafariText(@"Cannot Verify Server Identity")
          message:[NSString stringWithFormat:W6SafariText(@"Safari can’t verify the identity of “%@”. Would you like to continue anyway?"), host] confirm:W6SafariText(@"Continue")];
}

#pragma mark questions

- (void)askKind:(int)kind title:(NSString *)title message:(NSString *)message confirm:(NSString *)confirm {
    _alertKind = kind;
    _alert = [[UIAlertView alloc] initWithTitle:title message:message delegate:self
                              cancelButtonTitle:W6SafariText(kind == W6AlertFailure ? @"OK" : kind == W6AlertPlace ? @"Don’t Allow" : @"Cancel")
                              otherButtonTitles:confirm, nil];
    if (kind == W6AlertAuth)
        _alert.alertViewStyle = UIAlertViewStyleLoginAndPasswordInput;
    [_alert show];
}

- (void)tell:(NSString *)message {
    if (!_alert && _shown && [message length])
        [self askKind:W6AlertFailure title:W6SafariText(@"Cannot Open Page") message:message confirm:nil];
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
    else if (_core && _alertKind == W6AlertCertificate && confirmed && websix_accept_certificate([_refused UTF8String]))
        [self loadURL:[NSURL URLWithString:_refused]];
    else if (_core && _alertKind == W6AlertScripts && confirmed)
        [self toggleLargeScripts];
    else if (_core && _alertKind == W6AlertScript)
        websix_core_answer_dialog(_core, _alertID, confirmed || alert.numberOfButtons == 1, alert.alertViewStyle == UIAlertViewStylePlainTextInput ? [[[alert textFieldAtIndex:0] text] UTF8String] : NULL);
    [_alert autorelease];
    _alert = nil;
}

- (BOOL)offersLargeScripts {
    return _core && ![W6Settings largeScripts] && [[self host] length]
        && (websix_core_skipped_scripts(_core) > 0 || websix_large_scripts_site([[self host] UTF8String]));
}

- (BOOL)tryLargeScripts {
    NSString *host = [self host];
    // a private page asks, nothing of it is written down
    if (![host length] || W6TriedAt || websix_private_session())
        return NO;
    NSMutableDictionary *state = W6Scripts();
    // it has them already and stays empty
    if ([[state objectForKey:@"ask"] containsObject:host] || [[state objectForKey:@"pass"] containsObject:host])
        return NO;
    W6ScriptsAdd(state, host, @"pass");
    [state setObject:host forKey:@"tried"];
    if (![state writeToFile:W6ScriptsFile() atomically:YES]) {
        NSLog(@"webkit6: could not save the large script retry");
        return NO;
    }
    _triedAt = W6TriedAt = CACurrentMediaTime();
    _triedPage = websix_core_navigations(_core) + 1;
    if ([[NSProcessInfo processInfo] physicalMemory] < 700ULL * 1024 * 1024)
        [W6SafariPage dropHiddenPages];
    websix_large_scripts_pass_site([host UTF8String]);
    if (websix_core_load_again(_core))
        [self tellLoading:nil];
    return YES;
}

// a site that got them before gets them right away, and can end safari all the same: next time it asks then
- (void)watchPassedSite {
    if (!_shown)
        return;
    unsigned page = websix_core_navigations(_core);
    NSString *host = [self host];
    // the page before did well, this one is watched on its own
    if (W6TriedAt && _triedAt == W6TriedAt && (page > _triedPage || ![host isEqualToString:_passedHost]))
        W6ScriptsWentWell();
    // another tab is still watched, its turn ends when it is hidden
    if (W6TriedAt && _triedAt != W6TriedAt)
        return;
    // the address comes a little after the load has begun
    if (page == _passedPage && (host == _passedHost || [host isEqualToString:_passedHost]))
        return;
    _passedPage = page;
    [_passedHost release];
    _passedHost = [host copy];
    if (W6TriedAt || ![host length] || websix_private_session())
        return;
    NSMutableDictionary *state = W6Scripts();
    if (![[state objectForKey:@"pass"] containsObject:host])
        return;
    [state setObject:host forKey:@"tried"];
    if (![state writeToFile:W6ScriptsFile() atomically:YES]) {
        NSLog(@"webkit6: could not save the large script retry");
        return;
    }
    _triedAt = W6TriedAt = CACurrentMediaTime();
    _triedPage = page;
}

- (void)toggleLargeScripts {
    const char *host = [[self host] UTF8String];
    if (!host || !*host || !_core)
        return;
    BOOL allowed = websix_large_scripts_site(host) != 0;
    websix_large_scripts_set_site(host, !allowed);
    if (allowed && !websix_private_session())
        W6ScriptsAsk([self host]);
    [self reload];
}

- (UIViewController *)root { return W6Ivar(W6Browser(), "_rootViewController"); }

- (void)watchQuestions {
    char address[4096];
    int universal = 0;
    if (websix_core_take_external(_core, address, sizeof address, &universal)) {
        if (universal)
            websix_core_answer_external(_core, 0);
        else {
            NSString *text = [NSString stringWithUTF8String:address];
            // the phone asks before it calls
            if ([[text lowercaseString] hasPrefix:@"tel:"])
                text = [@"telprompt:" stringByAppendingString:[text substringFromIndex:4]];
            NSURL *url = [NSURL URLWithString:text];
            if (url)
                [[UIApplication sharedApplication] openURL:url];
        }
    }
    int accuracy = 0;
    int wanted = websix_core_geolocation_wanted(_core, &accuracy);
    if (wanted && !_location)
        _location = [[W6Location alloc] init];
    [_location updateForCore:_core wanted:wanted != 0 highAccuracy:accuracy != 0];
    websix_notification_request notification;
    while (websix_core_take_notification_request(_core, &notification))
        websix_core_notification_answer(_core, notification.id, 0);
    if (_alert || _sheet || _control || _picker || [self root].presentedViewController)
        return;
    websix_dialog dialog;
    if (websix_core_take_dialog(_core, &dialog)) {
        _alertID = dialog.id;
        _alertKind = W6AlertScript;
        BOOL alone = dialog.kind == WEBSIX_DIALOG_ALERT;
        _alert = [[UIAlertView alloc] initWithTitle:[NSString stringWithUTF8String:dialog.host] message:[NSString stringWithUTF8String:dialog.message] delegate:self
                                  cancelButtonTitle:W6SafariText(alone ? @"OK" : @"Cancel") otherButtonTitles:alone ? nil : W6SafariText(@"OK"), nil];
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
        [self askKind:W6AlertAuth title:[NSString stringWithUTF8String:auth.host] message:message confirm:W6SafariText(@"Log In")];
        return;
    }
    BOOL again = _placeWaits && _placePage == websix_core_navigations(_core);
    _placeWaits = NO;
    if (again || websix_core_take_geolocation_request(_core, &_place)) {
        _alertID = _place.id;
        [self askKind:W6AlertPlace title:[NSString stringWithUTF8String:_place.origin] message:W6SafariText(@"May this website use your current location?")
              confirm:W6SafariText(@"Allow")];
        return;
    }
    websix_hit hit;
    if (websix_core_take_hit(_core, &hit)) {
        [self offerHit:&hit];
        return;
    }
    websix_core *popup = websix_core_take_popup(_core);
    if (popup) {
        [self openPopup:popup];
        return;
    }
    [self watchControls];
}

- (void)openPopup:(websix_core *)popup {
    id document = [[W6Browser() tabController] openTabDocumentFromTabDocument:_document inBackground:NO animated:YES];
    W6SafariPage *page = [W6SafariPage takeOverDocument:document];
    if (!page || page->_core) {
        websix_core_destroy_async(popup);
        return;
    }
    page->_popup = YES;
    page->_openedFrom = _document;
    [page takeCore:popup];
    [page tellLoading:nil];
}

- (void)offerHit:(const websix_hit *)hit {
    [_sheetLink release];
    [_sheetImage release];
    _sheetLink = hit->link[0] ? [[NSString alloc] initWithUTF8String:hit->link] : nil;
    _sheetImage = hit->image[0] ? [[NSString alloc] initWithUTF8String:hit->image] : nil;
    if (!_sheetLink && !_sheetImage)
        return;
    _sheet = [[UIActionSheet alloc] initWithTitle:_sheetLink ? _sheetLink : _sheetImage delegate:self cancelButtonTitle:nil destructiveButtonTitle:nil otherButtonTitles:nil];
    if (_sheetLink) {
        [_sheet addButtonWithTitle:W6SafariText(@"Open")];
        [_sheet addButtonWithTitle:W6SafariText(@"Open in New Page")];
    }
    if (_sheetImage)
        [_sheet addButtonWithTitle:W6SafariText(@"Save Image")];
    [_sheet addButtonWithTitle:W6SafariText(@"Copy")];
    _sheet.cancelButtonIndex = [_sheet addButtonWithTitle:W6SafariText(@"Cancel")];
    [_sheet showInView:[W6Scroll() superview]];
}

- (void)actionSheet:(UIActionSheet *)sheet didDismissWithButtonIndex:(NSInteger)index {
    if (sheet != _sheet)
        return;
    NSString *pressed = index >= 0 && index != sheet.cancelButtonIndex ? [sheet buttonTitleAtIndex:index] : nil;
    [_sheet autorelease];
    _sheet = nil;
    NSURL *link = _sheetLink ? [NSURL URLWithString:_sheetLink] : nil;
    if (!pressed)
        return;
    if ([pressed isEqualToString:W6SafariText(@"Open")])
        [_document loadURL:link userDriven:YES];
    else if ([pressed isEqualToString:W6SafariText(@"Open in New Page")]) {
        id document = [[W6Browser() tabController] openTabDocumentFromTabDocument:_document inBackground:NO animated:YES];
        [document loadURL:link userDriven:YES];
    } else if ([pressed isEqualToString:W6SafariText(@"Copy")]) {
        if (link)
            [UIPasteboard generalPasteboard].URL = link;
        else
            [UIPasteboard generalPasteboard].string = _sheetImage;
    } else if ([pressed isEqualToString:W6SafariText(@"Save Image")] && _core) {
        websix_core_download(_core, [_sheetImage UTF8String]);
    }
}

// a file the page handed over: a picture goes to the photos when that was asked for, others are shown by the viewer of the system, which has
// the button for the apps that open them too. the bar of Safari shows how far it is
- (void)watchDownloads {
    websix_download list[8];
    int count = _shown ? websix_downloads_list(list, 8) : 0;
    BOOL running = NO;
    for (int i = 0; i < count; ++i) {
        if (list[i].state == WEBSIX_DOWNLOAD_RUNNING && !running) {
            running = YES;
            float part = list[i].total > 0 ? (float)((double)list[i].received / (double)list[i].total) : 0.5f;
            if (!_loading)
                [self showProgress:MAX(0.1f, MIN(0.95f, part))];
        }
        if (list[i].state == WEBSIX_DOWNLOAD_FAILED && !_alert) {
            websix_download_forget(list[i].id);
            [self tell:W6TCore([NSString stringWithUTF8String:list[i].error])];
        }
        if (list[i].state == WEBSIX_DOWNLOAD_DONE && !_opener && !_alert && !_sheet && !_control && !_picker && ![self root].presentedViewController) {
            websix_download_forget(list[i].id);
            [self openFile:[NSString stringWithUTF8String:list[i].path] photo:list[i].from_hit];
        }
    }
    if (_fetching && !running && !_loading)
        [self showProgress:0];
    _fetching = running;
}

- (void)openFile:(NSString *)path photo:(BOOL)photo {
    UIImage *image = photo ? [UIImage imageWithContentsOfFile:path] : nil;
    if (image) {
        UIImageWriteToSavedPhotosAlbum(image, nil, NULL, NULL);
        [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
        return;
    }
    _opener = [[UIDocumentInteractionController interactionControllerWithURL:[NSURL fileURLWithPath:path]] retain];
    _opener.delegate = self;
    if ([_opener presentPreviewAnimated:YES] || [_opener presentOptionsMenuFromRect:CGRectZero inView:[W6Scroll() superview] animated:YES])
        return;
    [_opener autorelease];
    _opener = nil;
    [self askKind:W6AlertFailure title:[path lastPathComponent] message:W6SafariText(@"No app on this iPhone opens this file.") confirm:nil];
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
    UIView *host = [W6Scroll() superview];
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
        [self giveUpInputWith:choice->multiple ? ^{ websix_core_choices_respond(core, identifier, NULL, -1); } : ^{ websix_core_choice_respond(core, identifier, -1); }];
        if (choice->multiple)
            _control = [[W6Pickers presentMultipleChoicesInView:host title:nil texts:texts flags:flags bottomInset:0 completion:^(NSIndexSet *chosen) {
                [_control release];
                _control = nil;
                [self inputDone];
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
                [self inputDone];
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
            [self inputDone];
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
        [self giveUpInputWith:^{ websix_core_files_respond(core, identifier, NULL, 0); }];
        [picker present];
        return;
    }
    websix_color_request color;
    if (websix_core_take_color(core, &color)) {
        unsigned identifier = color.id;
        [self giveUpInputWith:^{ websix_core_color_respond(core, identifier, NULL); }];
        _control = [[W6Pickers presentColorInView:host value:[NSString stringWithUTF8String:color.value] bottomInset:0 completion:^(NSString *hex) {
            [_control release];
            _control = nil;
            [self inputDone];
            websix_core_color_respond(core, identifier, [hex UTF8String]);
        }] retain];
        return;
    }
    websix_date_request date;
    if (websix_core_take_date(core, &date)) {
        unsigned identifier = date.id;
        [self giveUpInputWith:^{ websix_core_date_respond(core, identifier, NULL); }];
        _control = [[W6Pickers presentDateInView:host type:[NSString stringWithUTF8String:date.type] value:[NSString stringWithUTF8String:date.value]
                                         minimum:date.minimum maximum:date.maximum step:date.step bottomInset:0 completion:^(NSString *value) {
            [_control release];
            _control = nil;
            [self inputDone];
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
    UIViewController *root = [self root];
    if (!root) {
        _leavingVideo = 0;
        [controller release];
        return;
    }
    [root dismissViewControllerAnimated:animated completion:^{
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

#pragma mark find on page

- (int)find:(NSString *)text direction:(int)direction {
    if (!_core)
        return 0;
    if (!direction) {
        if (![text length]) {
            [self endFind];
            return 0;
        }
        [_findText release];
        _findText = [text copy];
        _finding = 1;
        _view.selectionHidden = YES;
        websix_core_find(_core, [text UTF8String], 0);
        // Safari wants the number at once, the core has it a moment later
        websix_find_state state = { 0, 0, 0 };
        for (int wait = 0; wait < 6 && !state.count; ++wait) {
            usleep(10000);
            websix_core_find_state(_core, &state);
        }
        return state.count;
    }
    // the search itself already stands on the first place
    if (_finding == 2)
        websix_core_find(_core, [_findText UTF8String], direction);
    else if (_finding)
        _finding = 2;
    return 0;
}

- (void)endFind {
    if (!_core || !_finding)
        return;
    _finding = 0;
    _view.selectionHidden = NO;
    websix_core_find_clear(_core);
}

// the answer comes a pass later than Safari expects it, its panel is told again
- (void)updateFind {
    if (!_finding || !_shown)
        return;
    websix_find_state state;
    websix_core_find_state(_core, &state);
    id browser = W6Browser(), address = W6Ivar(browser, "_addressView");
    Ivar count = class_getInstanceVariable(object_getClass(address), "_numberOfTextMatches");
    Ivar place = class_getInstanceVariable(object_getClass(browser), "_currentFindOnPageResultNumber");
    if (!count || !place)
        return;
    unsigned *shownCount = (unsigned *)((char *)address + ivar_getOffset(count));
    int *shownPlace = (int *)((char *)browser + ivar_getOffset(place));
    if (*shownCount == (unsigned)state.count && *shownPlace == state.index - 1)
        return;
    *shownCount = (unsigned)state.count;
    *shownPlace = state.index - 1;
    id panel = W6Ivar(browser, "_browserPanel");
    if ([panel respondsToSelector:@selector(updateUI)])
        [panel updateUI];
}

#pragma mark the page view

- (void)pageView:(W6PageView *)view tappedAtPoint:(CGPoint)point {
    if (!_core)
        return;
    CGFloat reach = 24;
    if (view.zoomScale > 1) {
        // the core does not know what the enlargement leaves outside of the screen
        CGPoint p = [view screenPointForViewportPoint:point];
        CGSize size = view.bounds.size;
        reach = MAX(0, MIN(reach, MIN(MIN(p.x, p.y), MIN(size.width - p.x, size.height - p.y) - 1)));
    }
    websix_core_tap_near(_core, (int)point.x, (int)point.y, (int)(reach / view.zoomScale));
}
- (void)pageViewTouched:(W6PageView *)view {
    (void)view;
    W6LastBusy = CACurrentMediaTime();
    [W6SafariLink wake];
}

- (void)pageViewDidScroll:(W6PageView *)view { (void)view; }
- (void)pageViewDidChangeRasterFactor:(W6PageView *)view {
    (void)view;
    [self layout];
}
- (int)pageView:(W6PageView *)view moveBarsBy:(int)distance {
    (void)view;
    UIScrollView *scroll = W6Scroll();
    if (!_shown)
        return 0;
    CGFloat from = scroll.contentOffset.y;
    CGFloat to = MIN([self barsHidden:YES], MAX([self barsHidden:NO], from + distance));
    if (fabs(to - from) < 0.5f)
        return 0;
    [scroll setContentOffset:CGPointMake(0, to)];
    return (int)lroundf(to - from);
}
- (void)pageView:(W6PageView *)view shareText:(NSString *)text fromRect:(CGRect)rect {
    (void)view;
    (void)rect;
    UIActivityViewController *share = [[[UIActivityViewController alloc] initWithActivityItems:[NSArray arrayWithObject:text] applicationActivities:nil] autorelease];
    [[self root] presentViewController:share animated:YES completion:nil];
}
@end
