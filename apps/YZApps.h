#import <UIKit/UIKit.h>
#import "../app/YZPageView.h"

// one page of the new engine inside a UIWebView of an app. the scroll view of the web view does the scrolling, so the bars of the
// app move as before, and the delegate hears what it heard from the engine of the system
@interface YZAppsPage : NSObject
+ (YZAppsPage *)pageOfWebView:(UIWebView *)web;
/* the page of a view that may have one, made when there is none yet. nil for a view that stays with the system */
+ (YZAppsPage *)takeOver:(UIWebView *)web;
+ (void)webViewGoes:(UIWebView *)web;
+ (void)start;
/* the page in the place of a document view of the system, NULL when there is none */
+ (yozora_core *)coreOfDocumentView:(id)view;
+ (void)releaseMemory;
+ (void)enterBackground;
+ (void)leaveBackground;
/* the app threw its cookies away */
+ (void)clearSiteData;
+ (BOOL)handlesURL:(NSURL *)url;
/* the view shows this page and not the one of the system */
@property(nonatomic, readonly) BOOL active;
@property(nonatomic, readonly) BOOL loading;
/* the page itself sets the size of the scroll view right now */
@property(nonatomic, readonly) BOOL sizing;
- (void)loadRequest:(NSURLRequest *)request;
- (void)loadHTML:(NSString *)html address:(NSURL *)url;
/* the view goes back to the engine of the system */
- (void)leave;
- (void)reload;
- (void)stop;
- (void)go:(int)offset;
- (BOOL)canGo:(int)offset;
- (NSURLRequest *)request;
- (NSString *)evaluate:(NSString *)script;
@end

/* loads past our engine */
void YZAppsSystemLoad(UIWebView *web, NSURLRequest *request);
/* the name the app gives itself to its pages */
void YZAppsTakeUserAgent(void);
@interface NSBundle (YZApps)
+ (NSBundle *)yz_appBundle;
@end
