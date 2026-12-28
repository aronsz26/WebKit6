// where Safari 6 hands its pages to the new engine. every hook falls back to Safari's own code for a tab without a page of ours
#import "YZSafari.h"
#import "../apps/YZWebClip.h"
#import "../app/YZSettings.h"
#import <objc/runtime.h>
#include "yozora_core.h"
#include <notify.h>
#include <unistd.h>

static id YZDocumentOf(id controller) { return YZIvar(controller, "_delegate"); }

static BOOL YZIsTab(id document) {
    static Class tab;
    if (!tab)
        tab = NSClassFromString(@"TabDocument");
    return tab && [document isKindOfClass:tab];
}

static IMP YZHook(NSString *name, NSString *selector, IMP replacement) {
    Class type = NSClassFromString(name);
    SEL sel = NSSelectorFromString(selector);
    Method method = type ? class_getInstanceMethod(type, sel) : NULL;
    if (!method) {
        NSLog(@"webkit6: %@ has no %@", name, selector);
        return NULL;
    }
    IMP before = method_getImplementation(method);
    if (!class_addMethod(type, sel, replacement, method_getTypeEncoding(method)))
        method_setImplementation(method, replacement);
    return before;
}

#pragma mark loading

// a page of its own that safari kept has run scripts
static BOOL appleRuns;

static void (*old_loadRequest)(id, SEL, NSURLRequest *, BOOL);
static void new_loadRequest(id self, SEL _cmd, NSURLRequest *request, BOOL userDriven) {
    id document = YZDocumentOf(self);
    NSURL *url = [request URL];
    if (YZIsTab(document)) {
        YZSafariPage *page = [YZSafariPage pageOfDocument:document];
        if (page && [[[url scheme] lowercaseString] isEqualToString:@"javascript"]) {
            [page runBookmarklet:[[[url absoluteString] substringFromIndex:11] stringByReplacingPercentEscapesUsingEncoding:NSUTF8StringEncoding]];
            return;
        }
        NSString *method = [request HTTPMethod];
        if (YZSafariHandlesURL(url) && ![[request HTTPBody] length] && (!method || [method isEqualToString:@"GET"])) {
            [document browserLoadingController:self willLoadRequest:request userDriven:userDriven];
            [[YZSafariPage takeOverDocument:document] loadURL:url];
            return;
        }
        if (page)
            [YZSafariPage leaveDocument:document];
    }
    appleRuns = YES;
    old_loadRequest(self, _cmd, request, userDriven);
}

static BOOL YZGo(id controller, int offset) {
    id document = YZDocumentOf(controller);
    if (!YZIsTab(document))
        return NO;
    YZWebLock();
    id item = [[[[document browserView] webView] backForwardList] itemAtIndex:offset];
    if (!item || !YZSafariHandlesURL([NSURL URLWithString:[item URLString]])) {
        [YZSafariPage leaveDocument:document];
        return NO;
    }
    [[YZSafariPage takeOverDocument:document] goToItem:item];
    return YES;
}

static void (*old_goBack)(id, SEL);
static void new_goBack(id self, SEL _cmd) {
    if (!YZGo(self, -1)) {
        appleRuns = YES;
        old_goBack(self, _cmd);
    }
}
static void (*old_goForward)(id, SEL);
static void new_goForward(id self, SEL _cmd) {
    if (!YZGo(self, 1)) {
        appleRuns = YES;
        old_goForward(self, _cmd);
    }
}
static void (*old_reload)(id, SEL);
static void new_reload(id self, SEL _cmd) {
    YZSafariPage *page = [YZSafariPage pageOfController:self];
    if (page) {
        [page reload];
        return;
    }
    appleRuns = YES;
    old_reload(self, _cmd);
}
static void (*old_stop)(id, SEL);
static void new_stop(id self, SEL _cmd) {
    YZSafariPage *page = [YZSafariPage pageOfController:self];
    if (page)
        [page stop];
    else
        old_stop(self, _cmd);
}
static BOOL (*old_isSecure)(id, SEL);
static BOOL new_isSecure(id self, SEL _cmd) {
    YZSafariPage *page = [YZSafariPage pageOfController:self];
    return page ? [page isSecure] : old_isSecure(self, _cmd);
}

#pragma mark tabs

static void (*old_goToItem)(id, SEL, id);
static void new_goToItem(id self, SEL _cmd, id item) {
    if (item && YZSafariHandlesURL([NSURL URLWithString:[item URLString]])) {
        YZSetFlag(self, "_wasOpenedFromHistory", YES);
        [[YZSafariPage takeOverDocument:self] goToItem:item];
        return;
    }
    [YZSafariPage leaveDocument:self];
    appleRuns = YES;
    old_goToItem(self, _cmd, item);
}
static void (*old_hibernate)(id, SEL);
static void new_hibernate(id self, SEL _cmd) {
    [YZSafariPage leaveDocument:self];
    old_hibernate(self, _cmd);
}
static void (*old_willClose)(id, SEL);
static void new_willClose(id self, SEL _cmd) {
    [YZSafariPage leaveDocument:self];
    old_willClose(self, _cmd);
}
static void (*old_dealloc)(id, SEL);
static void new_dealloc(id self, SEL _cmd) {
    [YZSafariPage leaveDocument:self];
    old_dealloc(self, _cmd);
}
static BOOL (*old_isReader)(id, SEL);
static BOOL new_isReader(id self, SEL _cmd) {
    YZSafariPage *page = [YZSafariPage pageOfDocument:self];
    return page ? [page hasArticle] : old_isReader(self, _cmd);
}
static void (*old_readerClicked)(id, SEL);
static void new_readerClicked(id self, SEL _cmd) {
    YZSafariPage *page = [YZSafariPage activePage];
    if (page)
        [page toggleReader];
    else
        old_readerClicked(self, _cmd);
}
static void (*old_detectReader)(id, SEL);
static void new_detectReader(id self, SEL _cmd) {
    if (![YZSafariPage pageOfDocument:self])
        old_detectReader(self, _cmd);
}
static BOOL (*old_supportsFind)(id, SEL);
static BOOL new_supportsFind(id self, SEL _cmd) { return [YZSafariPage pageOfDocument:self] ? YES : old_supportsFind(self, _cmd); }

static void (*old_thumbnail)(id, SEL, BOOL, BOOL);
static void new_thumbnail(id self, SEL _cmd, BOOL animated, BOOL synchronous) {
    // the picture of a page is made here, the web thread has none
    old_thumbnail(self, _cmd, animated, [YZSafariPage pageOfDocument:self] ? YES : synchronous);
}

#pragma mark the browser

static id (*old_snapshot)(id, SEL, id, CGSize, BOOL);
static id new_snapshot(id self, SEL _cmd, id document, CGSize size, BOOL aspect) {
    UIImage *image = [[YZSafariPage pageOfDocument:document] pictureOfSize:size];
    if (!image)
        return old_snapshot(self, _cmd, document, size, aspect);
    return [[[NSClassFromString(@"TabSnapshot") alloc] initWithImage:(id)[image CGImage]] autorelease];
}

// the page in the web view of the tab in front, for "Add to Home Screen"
static yozora_core *YZCoreOfView(id view) {
    id document = [[[NSClassFromString(@"BrowserController") sharedBrowserController] tabController] activeTabDocument];
    return view && [document browserView] == view ? [[YZSafariPage pageOfDocument:document] core] : NULL;
}
static void (*old_iconSnapshot)(id, SEL, id, void (^)(id));
static void new_iconSnapshot(id self, SEL _cmd, id document, void (^done)(id)) {
    UIImage *image = [[YZSafariPage pageOfDocument:document] pictureOfSize:CGSizeMake(57, 57)];
    if (!image || !done) {
        old_iconSnapshot(self, _cmd, document, done);
        return;
    }
    id snapshot = [[[NSClassFromString(@"TabSnapshot") alloc] initWithImage:(id)[image CGImage]] autorelease];
    done = [[done copy] autorelease];
    dispatch_async(dispatch_get_main_queue(), ^{ done(snapshot); });
}

static CGSize (*old_contentSize)(id, SEL);
static CGSize new_contentSize(id self, SEL _cmd) {
    if (![[YZSafariPage activePage] isShown])
        return old_contentSize(self, _cmd);
    CGSize size = [(UIView *)YZIvar(self, "_scrollView") bounds].size;
    return CGSizeMake(size.width, size.height + [self contentFrameInScrollView].origin.y);
}
static BOOL (*old_scrollToTop)(id, SEL, id);
static BOOL new_scrollToTop(id self, SEL _cmd, id scroll) {
    YZSafariPage *page = [YZSafariPage activePage];
    if (![page isShown] || scroll != YZIvar(self, "_scrollView"))
        return old_scrollToTop(self, _cmd, scroll);
    [page scrollToTop];
    return NO;
}
// the scroll view only carries the address. when a page went down by itself, to a place in it, that still stands at its top, and then the system
// gives up before it asks above
static void (*old_statusTap)(id, SEL, CGPoint, void (^)(BOOL));
static void new_statusTap(id self, SEL _cmd, CGPoint point, void (^done)(BOOL)) {
    UIScrollView *scroll = self;
    YZSafariPage *page = scroll == YZIvar([NSClassFromString(@"BrowserController") sharedBrowserController], "_scrollView") ? [YZSafariPage activePage] : nil;
    if (![page isShown] || !scroll.scrollsToTop || fabs(scroll.contentOffset.y + scroll.contentInset.top) >= 0.5f || yozora_core_scroll_y([page core]) <= 0) {
        old_statusTap(self, _cmd, point, done);
        return;
    }
    [page scrollToTop];
    if (done)
        done(YES);
}
static void (*old_private)(id, SEL, BOOL);
static void new_private(id self, SEL _cmd, BOOL enabled) {
    old_private(self, _cmd, enabled);
    [YZSafariPage settingsChanged];
}
static void (*old_highlight)(id, SEL, BOOL);
static void new_highlight(id self, SEL _cmd, BOOL forward) {
    YZSafariPage *page = [YZSafariPage activePage];
    if ([page isShown])
        [page find:nil direction:forward ? 1 : -1];
    else
        old_highlight(self, _cmd, forward);
}
static void (*old_findPanel)(id, SEL, BOOL);
static void new_findPanel(id self, SEL _cmd, BOOL shown) {
    old_findPanel(self, _cmd, shown);
    if (!shown)
        [[YZSafariPage activePage] endFind];
}
static void (*old_doFind)(id, SEL, NSString *, id);
static void new_doFind(id self, SEL _cmd, NSString *text, id view) {
    YZSafariPage *page = [YZSafariPage activePage];
    if (![page isShown]) {
        old_doFind(self, _cmd, text, view);
        return;
    }
    YZSetIvar(self, "_searchTextForFindOnPage", [[text copy] autorelease]);
    Ivar count = class_getInstanceVariable(object_getClass(self), "_numberOfTextMatches");
    if (count)
        *(unsigned *)((char *)self + ivar_getOffset(count)) = (unsigned)[page find:text direction:0];
}
static void (*old_cancelFind)(id, SEL);
static void new_cancelFind(id self, SEL _cmd) {
    old_cancelFind(self, _cmd);
    [[YZSafariPage activePage] endFind];
}

#pragma mark large scripts in the panel of the share button

@interface YZScriptsActivity : UIActivity
@end
@implementation YZScriptsActivity
- (NSString *)activityType { return @"com.aronsz26.webkit6.scripts"; }
- (NSString *)activityTitle {
    NSString *host = [[YZSafariPage activePage] host];
    return YZSafariText(host && yozora_large_scripts_site([host UTF8String]) ? @"Large Scripts Off" : @"Allow Large Scripts");
}
- (UIImage *)activityImage {
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(43, 43), NO, 0);
    [[UIColor whiteColor] set];
    NSString *text = @"JS";
    UIFont *font = [UIFont boldSystemFontOfSize:24];
    CGSize size = [text sizeWithFont:font];
    [text drawAtPoint:CGPointMake((43 - size.width) / 2, (43 - size.height) / 2) withFont:font];
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return image;
}
- (BOOL)canPerformWithActivityItems:(NSArray *)items {
    (void)items;
    return [[YZSafariPage activePage] offersLargeScripts];
}
- (void)performActivity {
    [[YZSafariPage activePage] toggleLargeScripts];
    [self activityDidFinish:YES];
}
@end

static NSArray *(*old_activities)(id, SEL);
static NSArray *new_activities(id self, SEL _cmd) {
    NSArray *activities = old_activities(self, _cmd);
    if (![[YZSafariPage activePage] offersLargeScripts])
        return activities;
    return [(activities ? activities : [NSArray array]) arrayByAddingObject:[[[YZScriptsActivity alloc] init] autorelease]];
}

#pragma mark memory warnings

// a warning asks the old engine to throw its code away and to collect. when nothing of it runs that starts it first, with the last of the
// memory: nike.com ended a 4S in there
static void (*old_discard)(id, SEL);
static void new_discard(id self, SEL _cmd) {
    if (appleRuns)
        old_discard(self, _cmd);
}
static void (*old_collect)(id, SEL);
static void new_collect(id self, SEL _cmd) {
    if (appleRuns)
        old_collect(self, _cmd);
}

static IMP YZHookClass(NSString *name, NSString *selector, IMP replacement) {
    Class type = object_getClass(NSClassFromString(name));
    Method method = type ? class_getInstanceMethod(type, NSSelectorFromString(selector)) : NULL;
    if (!method) {
        NSLog(@"webkit6: %@ has no +%@", name, selector);
        return NULL;
    }
    return method_setImplementation(method, replacement);
}

#pragma mark start

@interface YZSafariWatcher : NSObject
@end
@implementation YZSafariWatcher
+ (void)memory { [YZSafariPage releaseMemory]; }
+ (void)background { [YZSafariPage enterBackground]; }
+ (void)foreground { [YZSafariPage leaveBackground]; }
@end

#define YZTake(name, owner, message) old_##name = (__typeof__(old_##name))YZHook(@owner, @message, (IMP)new_##name)

__attribute__((visibility("default"))) void webkit6_safari_start(void) {
    // ios gives a process one region for generated code: it is taken before the engine of the system asks for it
    yozora_initialize_javascript();
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    YZTake(loadRequest, "WebUIBrowserLoadingController", "_loadRequest:userDriven:");
    old_discard = (__typeof__(old_discard))YZHookClass(@"WebView", @"discardAllCompiledCode", (IMP)new_discard);
    old_collect = (__typeof__(old_collect))YZHookClass(@"WebView", @"garbageCollectNow", (IMP)new_collect);
    YZTake(goBack, "WebUIBrowserLoadingController", "goBack");
    YZTake(goForward, "WebUIBrowserLoadingController", "goForward");
    YZTake(reload, "WebUIBrowserLoadingController", "reload");
    YZTake(stop, "WebUIBrowserLoadingController", "stopLoading");
    YZTake(isSecure, "WebUIBrowserLoadingController", "isSecure");
    YZTake(goToItem, "TabDocument", "goToHistoryItem:");
    YZTake(hibernate, "TabDocument", "hibernate");
    YZTake(willClose, "TabDocument", "willClose");
    YZTake(dealloc, "TabDocument", "dealloc");
    YZTake(isReader, "TabDocument", "isReaderAvailable");
    YZTake(detectReader, "TabDocument", "_detectReaderAvailabilityNow");
    YZTake(readerClicked, "AddressView", "_readerButtonClicked");
    YZTake(supportsFind, "TabDocument", "supportsFindOnPage");
    YZTake(thumbnail, "TabDocument", "updateTabThumbnailAnimated:synchronous:");
    YZTake(snapshot, "BrowserController", "snapshotForTabDocument:withSize:maintainAspectRatio:");
    YZTake(iconSnapshot, "BrowserController", "iconSizedSnapshotForTabDocument:withCompletion:");
    YZTake(contentSize, "BrowserController", "scrollViewContentSize");
    YZTake(scrollToTop, "BrowserController", "scrollViewShouldScrollToTop:");
    YZTake(statusTap, "UIScrollView", "_scrollToTopFromTouchAtScreenLocation:resultHandler:");
    YZTake(private, "BrowserController", "_setPrivateBrowsingEnabled:");
    YZTake(highlight, "BrowserController", "_highlightFindOnPageMatch:");
    YZTake(findPanel, "BrowserController", "_setShowingFindOnPagePanel:");
    YZTake(doFind, "AddressView", "doFindOnPage:inWebView:");
    YZTake(cancelFind, "AddressView", "cancelFindOnPage");
    YZTake(activities, "ActionPanelActivityItemsSource", "_customActivities");
    YZWebClipStart(YZCoreOfView, YES);
    // for tests only, and only while the log is kept: what holds the memory
    if (!access("/private/var/lib/webkit6/data/log.txt", W_OK)) {
        static int token;
        notify_register_dispatch("com.aronsz26.webkit6.memory", &token, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_HIGH, 0), ^(int which) {
            (void)which;
            yozora_log_memory();
        });
    }
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:[YZSafariWatcher class] selector:@selector(memory) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    [center addObserver:[YZSafariWatcher class] selector:@selector(background) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [center addObserver:[YZSafariWatcher class] selector:@selector(foreground) name:UIApplicationWillEnterForegroundNotification object:nil];
    [pool drain];
}
