// where Safari 6 hands its pages to the new engine. every hook falls back to Safari's own code for a tab without a page of ours
#import "W6Safari.h"
#import "../apps/W6WebClip.h"
#import "../app/W6Settings.h"
#import <objc/runtime.h>
#include "websix_core.h"
#include <notify.h>
#include <unistd.h>

static id W6DocumentOf(id controller) { return W6Ivar(controller, "_delegate"); }

static BOOL W6IsTab(id document) {
    static Class tab;
    if (!tab)
        tab = NSClassFromString(@"TabDocument");
    return tab && [document isKindOfClass:tab];
}

static IMP W6Hook(NSString *name, NSString *selector, IMP replacement) {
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
    id document = W6DocumentOf(self);
    NSURL *url = [request URL];
    if (W6IsTab(document)) {
        W6SafariPage *page = [W6SafariPage pageOfDocument:document];
        if (page && [[[url scheme] lowercaseString] isEqualToString:@"javascript"]) {
            [page runBookmarklet:[[[url absoluteString] substringFromIndex:11] stringByReplacingPercentEscapesUsingEncoding:NSUTF8StringEncoding]];
            return;
        }
        NSString *method = [request HTTPMethod];
        if (W6SafariHandlesURL(url) && ![request HTTPBodyStream] && ![[request HTTPBody] length] &&
            [request HTTPShouldHandleCookies] && ![request valueForHTTPHeaderField:@"Cookie"] &&
            ![request valueForHTTPHeaderField:@"Authorization"] && (!method || [method isEqualToString:@"GET"])) {
            [document browserLoadingController:self willLoadRequest:request userDriven:userDriven];
            [[W6SafariPage takeOverDocument:document] loadURL:url];
            return;
        }
        if (page)
            [W6SafariPage leaveDocument:document];
    }
    appleRuns = YES;
    old_loadRequest(self, _cmd, request, userDriven);
}

static BOOL W6Go(id controller, int offset) {
    id document = W6DocumentOf(controller);
    if (!W6IsTab(document))
        return NO;
    W6WebLock();
    id item = [[[[document browserView] webView] backForwardList] itemAtIndex:offset];
    if (!item || !W6SafariHandlesURL([NSURL URLWithString:[item URLString]])) {
        [W6SafariPage leaveDocument:document];
        return NO;
    }
    [[W6SafariPage takeOverDocument:document] goToItem:item];
    return YES;
}

static void (*old_goBack)(id, SEL);
static void new_goBack(id self, SEL _cmd) {
    if (!W6Go(self, -1)) {
        appleRuns = YES;
        old_goBack(self, _cmd);
    }
}
static void (*old_goForward)(id, SEL);
static void new_goForward(id self, SEL _cmd) {
    if (!W6Go(self, 1)) {
        appleRuns = YES;
        old_goForward(self, _cmd);
    }
}
static void (*old_reload)(id, SEL);
static void new_reload(id self, SEL _cmd) {
    W6SafariPage *page = [W6SafariPage pageOfController:self];
    if (page) {
        [page reload];
        return;
    }
    appleRuns = YES;
    old_reload(self, _cmd);
}
static void (*old_stop)(id, SEL);
static void new_stop(id self, SEL _cmd) {
    W6SafariPage *page = [W6SafariPage pageOfController:self];
    if (page)
        [page stop];
    else
        old_stop(self, _cmd);
}
static BOOL (*old_isSecure)(id, SEL);
static BOOL new_isSecure(id self, SEL _cmd) {
    W6SafariPage *page = [W6SafariPage pageOfController:self];
    return page ? [page isSecure] : old_isSecure(self, _cmd);
}

#pragma mark tabs

static void (*old_goToItem)(id, SEL, id);
static void new_goToItem(id self, SEL _cmd, id item) {
    if (item && W6SafariHandlesURL([NSURL URLWithString:[item URLString]])) {
        W6SetFlag(self, "_wasOpenedFromHistory", YES);
        [[W6SafariPage takeOverDocument:self] goToItem:item];
        return;
    }
    [W6SafariPage leaveDocument:self];
    appleRuns = YES;
    old_goToItem(self, _cmd, item);
}
static void (*old_hibernate)(id, SEL);
static void new_hibernate(id self, SEL _cmd) {
    [W6SafariPage leaveDocument:self];
    old_hibernate(self, _cmd);
}
static void (*old_willClose)(id, SEL);
static void new_willClose(id self, SEL _cmd) {
    [W6SafariPage leaveDocument:self];
    old_willClose(self, _cmd);
}
static void (*old_dealloc)(id, SEL);
static void new_dealloc(id self, SEL _cmd) {
    [W6SafariPage leaveDocument:self];
    old_dealloc(self, _cmd);
}
static BOOL (*old_isReader)(id, SEL);
static BOOL new_isReader(id self, SEL _cmd) {
    W6SafariPage *page = [W6SafariPage pageOfDocument:self];
    return page ? [page hasArticle] : old_isReader(self, _cmd);
}
static void (*old_readerClicked)(id, SEL);
static void new_readerClicked(id self, SEL _cmd) {
    W6SafariPage *page = [W6SafariPage activePage];
    if (page)
        [page toggleReader];
    else
        old_readerClicked(self, _cmd);
}
static void (*old_detectReader)(id, SEL);
static void new_detectReader(id self, SEL _cmd) {
    if (![W6SafariPage pageOfDocument:self])
        old_detectReader(self, _cmd);
}
static BOOL (*old_supportsFind)(id, SEL);
static BOOL new_supportsFind(id self, SEL _cmd) { return [W6SafariPage pageOfDocument:self] ? YES : old_supportsFind(self, _cmd); }

static void (*old_thumbnail)(id, SEL, BOOL, BOOL);
static void new_thumbnail(id self, SEL _cmd, BOOL animated, BOOL synchronous) {
    // the picture of a page is made here, the web thread has none
    old_thumbnail(self, _cmd, animated, [W6SafariPage pageOfDocument:self] ? YES : synchronous);
}

#pragma mark the browser

static id (*old_snapshot)(id, SEL, id, CGSize, BOOL);
static id new_snapshot(id self, SEL _cmd, id document, CGSize size, BOOL aspect) {
    UIImage *image = [[W6SafariPage pageOfDocument:document] pictureOfSize:size];
    if (!image)
        return old_snapshot(self, _cmd, document, size, aspect);
    return [[[NSClassFromString(@"TabSnapshot") alloc] initWithImage:(id)[image CGImage]] autorelease];
}

// the page in the web view of the tab in front, for "Add to Home Screen"
static websix_core *W6CoreOfView(id view) {
    id document = [[[NSClassFromString(@"BrowserController") sharedBrowserController] tabController] activeTabDocument];
    return view && [document browserView] == view ? [[W6SafariPage pageOfDocument:document] core] : NULL;
}
static void (*old_iconSnapshot)(id, SEL, id, void (^)(id));
static void new_iconSnapshot(id self, SEL _cmd, id document, void (^done)(id)) {
    UIImage *image = [[W6SafariPage pageOfDocument:document] pictureOfSize:CGSizeMake(57, 57)];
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
    if (![[W6SafariPage activePage] isShown])
        return old_contentSize(self, _cmd);
    CGSize size = [(UIView *)W6Ivar(self, "_scrollView") bounds].size;
    return CGSizeMake(size.width, size.height + [self contentFrameInScrollView].origin.y);
}
static BOOL (*old_scrollToTop)(id, SEL, id);
static BOOL new_scrollToTop(id self, SEL _cmd, id scroll) {
    W6SafariPage *page = [W6SafariPage activePage];
    if (![page isShown] || scroll != W6Ivar(self, "_scrollView"))
        return old_scrollToTop(self, _cmd, scroll);
    [page scrollToTop];
    return NO;
}
// the scroll view only carries the address. when a page went down by itself, to a place in it, that still stands at its top, and then the system
// gives up before it asks above
static void (*old_statusTap)(id, SEL, CGPoint, void (^)(BOOL));
static void new_statusTap(id self, SEL _cmd, CGPoint point, void (^done)(BOOL)) {
    UIScrollView *scroll = self;
    W6SafariPage *page = scroll == W6Ivar([NSClassFromString(@"BrowserController") sharedBrowserController], "_scrollView") ? [W6SafariPage activePage] : nil;
    if (![page isShown] || !scroll.scrollsToTop || fabs(scroll.contentOffset.y + scroll.contentInset.top) >= 0.5f || ![page canScrollToTop]) {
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
    [W6SafariPage settingsChanged];
}
static void (*old_highlight)(id, SEL, BOOL);
static void new_highlight(id self, SEL _cmd, BOOL forward) {
    W6SafariPage *page = [W6SafariPage activePage];
    if ([page isShown])
        [page find:nil direction:forward ? 1 : -1];
    else
        old_highlight(self, _cmd, forward);
}
static void (*old_findPanel)(id, SEL, BOOL);
static void new_findPanel(id self, SEL _cmd, BOOL shown) {
    old_findPanel(self, _cmd, shown);
    if (!shown)
        [[W6SafariPage activePage] endFind];
}
static void (*old_doFind)(id, SEL, NSString *, id);
static void new_doFind(id self, SEL _cmd, NSString *text, id view) {
    W6SafariPage *page = [W6SafariPage activePage];
    if (![page isShown]) {
        old_doFind(self, _cmd, text, view);
        return;
    }
    W6SetIvar(self, "_searchTextForFindOnPage", [[text copy] autorelease]);
    Ivar count = class_getInstanceVariable(object_getClass(self), "_numberOfTextMatches");
    if (count)
        *(unsigned *)((char *)self + ivar_getOffset(count)) = (unsigned)[page find:text direction:0];
}
static void (*old_cancelFind)(id, SEL);
static void new_cancelFind(id self, SEL _cmd) {
    old_cancelFind(self, _cmd);
    [[W6SafariPage activePage] endFind];
}

#pragma mark large scripts in the panel of the share button

@interface W6ScriptsActivity : UIActivity
@end
@implementation W6ScriptsActivity
- (NSString *)activityType { return @"com.aronsz26.webkit6.scripts"; }
- (NSString *)activityTitle {
    NSString *host = [[W6SafariPage activePage] host];
    return W6SafariText(host && websix_large_scripts_site([host UTF8String]) ? @"Large Scripts Off" : @"Allow Large Scripts");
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
    return [[W6SafariPage activePage] offersLargeScripts];
}
- (void)performActivity {
    [[W6SafariPage activePage] toggleLargeScripts];
    [self activityDidFinish:YES];
}
@end

static NSArray *(*old_activities)(id, SEL);
static NSArray *new_activities(id self, SEL _cmd) {
    NSArray *activities = old_activities(self, _cmd);
    if (![[W6SafariPage activePage] offersLargeScripts])
        return activities;
    return [(activities ? activities : [NSArray array]) arrayByAddingObject:[[[W6ScriptsActivity alloc] init] autorelease]];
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

static IMP W6HookClass(NSString *name, NSString *selector, IMP replacement) {
    Class type = object_getClass(NSClassFromString(name));
    Method method = type ? class_getInstanceMethod(type, NSSelectorFromString(selector)) : NULL;
    if (!method) {
        NSLog(@"webkit6: %@ has no +%@", name, selector);
        return NULL;
    }
    return method_setImplementation(method, replacement);
}

#pragma mark start

@interface W6SafariWatcher : NSObject
@end
@implementation W6SafariWatcher
+ (void)memory { [W6SafariPage releaseMemory]; }
+ (void)background { [W6SafariPage enterBackground]; }
+ (void)foreground { [W6SafariPage leaveBackground]; }
@end

#define W6Take(name, owner, message) old_##name = (__typeof__(old_##name))W6Hook(@owner, @message, (IMP)new_##name)

__attribute__((visibility("default"))) void webkit6_safari_start(void) {
    // ios gives a process one region for generated code: it is taken before the engine of the system asks for it
    websix_initialize_javascript();
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    W6Take(loadRequest, "WebUIBrowserLoadingController", "_loadRequest:userDriven:");
    old_discard = (__typeof__(old_discard))W6HookClass(@"WebView", @"discardAllCompiledCode", (IMP)new_discard);
    old_collect = (__typeof__(old_collect))W6HookClass(@"WebView", @"garbageCollectNow", (IMP)new_collect);
    W6Take(goBack, "WebUIBrowserLoadingController", "goBack");
    W6Take(goForward, "WebUIBrowserLoadingController", "goForward");
    W6Take(reload, "WebUIBrowserLoadingController", "reload");
    W6Take(stop, "WebUIBrowserLoadingController", "stopLoading");
    W6Take(isSecure, "WebUIBrowserLoadingController", "isSecure");
    W6Take(goToItem, "TabDocument", "goToHistoryItem:");
    W6Take(hibernate, "TabDocument", "hibernate");
    W6Take(willClose, "TabDocument", "willClose");
    W6Take(dealloc, "TabDocument", "dealloc");
    W6Take(isReader, "TabDocument", "isReaderAvailable");
    W6Take(detectReader, "TabDocument", "_detectReaderAvailabilityNow");
    W6Take(readerClicked, "AddressView", "_readerButtonClicked");
    W6Take(supportsFind, "TabDocument", "supportsFindOnPage");
    W6Take(thumbnail, "TabDocument", "updateTabThumbnailAnimated:synchronous:");
    W6Take(snapshot, "BrowserController", "snapshotForTabDocument:withSize:maintainAspectRatio:");
    W6Take(iconSnapshot, "BrowserController", "iconSizedSnapshotForTabDocument:withCompletion:");
    W6Take(contentSize, "BrowserController", "scrollViewContentSize");
    W6Take(scrollToTop, "BrowserController", "scrollViewShouldScrollToTop:");
    W6Take(statusTap, "UIScrollView", "_scrollToTopFromTouchAtScreenLocation:resultHandler:");
    W6Take(private, "BrowserController", "_setPrivateBrowsingEnabled:");
    W6Take(highlight, "BrowserController", "_highlightFindOnPageMatch:");
    W6Take(findPanel, "BrowserController", "_setShowingFindOnPagePanel:");
    W6Take(doFind, "AddressView", "doFindOnPage:inWebView:");
    W6Take(cancelFind, "AddressView", "cancelFindOnPage");
    W6Take(activities, "ActionPanelActivityItemsSource", "_customActivities");
    W6WebClipStart(W6CoreOfView, YES);
    // for tests only, and only while the log is kept: what holds the memory
    if (!access("/private/var/lib/webkit6/data/log.txt", W_OK)) {
        static int token;
        notify_register_dispatch("com.aronsz26.webkit6.memory", &token, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_HIGH, 0), ^(int which) {
            (void)which;
            websix_log_memory();
        });
    }
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:[W6SafariWatcher class] selector:@selector(memory) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    [center addObserver:[W6SafariWatcher class] selector:@selector(background) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [center addObserver:[W6SafariWatcher class] selector:@selector(foreground) name:UIApplicationWillEnterForegroundNotification object:nil];
    [pool drain];
}
