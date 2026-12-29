#import <UIKit/UIKit.h>
#import "../app/YZPageView.h"

// the library, its fonts and pictures, and what pages keep. on the data partition: the system partition of a 4S has no room for it
#define YZSafariResources @"/private/var/lib/webkit6"

// reads the settings file again, the settings pane wrote it
void YZSafariReloadSettings(void);

// the calls of Safari 6 and of its WebKit that are used here. they are sent to objects of classes this library does not link to
@interface NSObject (YZSafariCalls)
+ (id)sharedBrowserController;
- (id)tabController;
- (id)activeTabDocument;
- (NSArray *)tabDocuments;
- (id)openTabDocumentFromTabDocument:(id)document inBackground:(BOOL)background animated:(BOOL)animated;
- (void)closeTabDocument:(id)document animated:(BOOL)animated;
- (void)setActiveTabDocument:(id)document animated:(BOOL)animated;
- (void)updateTabThumbnailAnimated:(BOOL)animated synchronous:(BOOL)synchronous;
- (void)processUpdatedSnapshot:(id)snapshot animated:(BOOL)animated;
- (void)setNeedsNewThumbnail;
- (id)snapshotForTabDocument:(id)document;
- (CGRect)contentFrameInScrollView;
- (BOOL)interfaceFillsScreen;
- (float)minimumVerticalContentOffset;
- (void)updateScrollViewContentSize;
- (void)setProgress:(float)progress forceUpdate:(BOOL)force;
- (BOOL)privateBrowsingEnabled;
- (id)browserView;
- (id)webView;
- (id)preferences;
- (BOOL)isJavaScriptEnabled;
- (id)backForwardList;
- (id)itemAtIndex:(int)index;
- (int)backListCount;
- (int)forwardListCount;
- (void)goToItem:(id)item;
- (void)addItem:(id)item;
- (void)removeItem:(id)item;
- (id)currentItem;
- (NSString *)URLString;
- (id)initWithURLString:(NSString *)url title:(NSString *)title lastVisitedTimeInterval:(NSTimeInterval)time;
- (void)_setTitle:(NSString *)title;
+ (id)optionalSharedHistory;
- (void)_visitedURL:(NSURL *)url withTitle:(NSString *)title method:(NSString *)method wasFailure:(BOOL)failure increaseVisitCount:(BOOL)increase;
- (void)goToHistoryItem:(id)item;
- (void)loadURL:(NSURL *)url userDriven:(BOOL)userDriven;
- (void)setTitle:(NSString *)title;
- (void)setURL:(NSURL *)url;
- (void)_updateURLString;
- (void)setEstimatedProgress:(float)progress;
- (void)_updateBackForward;
- (void)_tryMultipleURLs:(NSArray *)urls forWebClip:(id)clip;
- (void)browserLoadingControllerDidStartLoading:(id)controller;
- (void)browserLoadingController:(id)controller didFinishLoadingWithError:(NSError *)error dataSource:(id)source;
- (void)browserLoadingControllerDidUpdateSecurity:(id)controller;
- (void)browserLoadingControllerDidUpdateTitle:(id)controller;
- (void)browserLoadingController:(id)controller willLoadRequest:(NSURLRequest *)request userDriven:(BOOL)userDriven;
- (void)updateUI;
- (void)layoutReaderButton;
- (UIButton *)readerButton;
- (void)setHideShowImage:(BOOL)hide;
- (void)updateTitle:(BOOL)force forTabDocument:(id)document;
@end

id YZIvar(id object, const char *name);
void YZSetIvar(id object, const char *name, id value);
void YZSetFlag(id object, const char *name, BOOL value);
void YZWebLock(void);
NSString *YZSafariText(NSString *english);

// one page of the new engine in the place of the web view of a tab
@interface YZSafariPage : NSObject
+ (YZSafariPage *)pageOfDocument:(id)document;
+ (YZSafariPage *)pageOfController:(id)controller;
/* makes the page of a tab when there is none yet */
+ (YZSafariPage *)takeOverDocument:(id)document;
+ (YZSafariPage *)activePage;
/* the tab goes back to the web view of the system, or closes */
+ (void)leaveDocument:(id)document;
+ (NSArray *)pages;
+ (void)releaseMemory;
+ (void)watchScriptsAtTime:(CFTimeInterval)time;
+ (void)makeRoom;
+ (void)enterBackground;
+ (void)leaveBackground;
+ (void)settingsChanged;
- (void)loadURL:(NSURL *)url;
/* the list of the tab already stands at the item, or is moved to it */
- (void)goToItem:(id)item;
- (void)reload;
- (void)stop;
- (BOOL)canScrollToTop;
- (void)scrollToTop;
- (void)runBookmarklet:(NSString *)source;
- (UIImage *)pictureOfSize:(CGSize)size;
- (BOOL)isSecure;
- (BOOL)isShown;
/* a text starts a search and gives the number of places, no text goes to the next or the last one */
- (int)find:(NSString *)text direction:(int)direction;
- (void)endFind;
- (NSString *)host;
- (yozora_core *)core;
/* whether scripts were left out, or were allowed on this site by the person */
- (BOOL)offersLargeScripts;
- (void)toggleLargeScripts;
/* the button of the reader in the bar */
- (BOOL)hasArticle;
- (void)toggleReader;
@end

BOOL YZSafariHandlesURL(NSURL *url);
