#import <UIKit/UIKit.h>

/* armv7 builds against the ios 5 sdk and runs on 5 to 10, arm64 against a current sdk and runs on 7 and
   later. each uses the calls its sdk has for the oldest system of its slice */
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 70000
#define W6TextAlignmentLeft NSTextAlignmentLeft
#define W6TextAlignmentCenter NSTextAlignmentCenter
#define W6TextAlignmentRight NSTextAlignmentRight
#define W6LineBreakTailTruncation NSLineBreakByTruncatingTail
#define W6LineBreakWordWrapping NSLineBreakByWordWrapping
#define W6TextColorAttribute NSForegroundColorAttributeName
#else
#define W6TextAlignmentLeft UITextAlignmentLeft
#define W6TextAlignmentCenter UITextAlignmentCenter
#define W6TextAlignmentRight UITextAlignmentRight
#define W6LineBreakTailTruncation UILineBreakModeTailTruncation
#define W6LineBreakWordWrapping UILineBreakModeWordWrap
#define W6TextColorAttribute UITextAttributeTextColor
#endif

static inline CGSize W6TextSize(NSString *text, UIFont *font) {
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 70000
    return [text sizeWithAttributes:[NSDictionary dictionaryWithObject:font forKey:NSFontAttributeName]];
#else
    return [text sizeWithFont:font];
#endif
}

static inline void W6DrawText(NSString *text, CGPoint point, UIFont *font, UIColor *color) {
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 70000
    [text drawAtPoint:point withAttributes:[NSDictionary dictionaryWithObjectsAndKeys:font, NSFontAttributeName, color, NSForegroundColorAttributeName, nil]];
#else
    [color setFill];
    [text drawAtPoint:point withFont:font];
#endif
}

/* a label that shrinks its text to fit, down to three quarters of its size */
static inline void W6ShrinkToFit(UILabel *label) {
    label.adjustsFontSizeToFitWidth = YES;
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 70000
    label.minimumScaleFactor = 0.75f;
#else
    label.minimumFontSize = label.font.pointSize * 0.75f;
#endif
}

/* the status bar over a dark toolbar: light text from iOS 7, the black bar before */
static inline UIStatusBarStyle W6StatusBarStyle(BOOL dark) {
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 70000
    return dark ? UIStatusBarStyleLightContent : UIStatusBarStyleDefault;
#else
    return dark ? UIStatusBarStyleBlackOpaque : UIStatusBarStyleDefault;
#endif
}

/* the system picks the placeholder color for the light look, black on black in dark themes. an attributed
   placeholder fixes it from ios 6, ios 5 draws a fixed light gray. the key is the literal string, the ios 5
   sdk has no constant */
static inline void W6SetPlaceholder(UITextField *field, NSString *text, UIColor *color) {
    field.placeholder = text;
    SEL setter = NSSelectorFromString(@"setAttributedPlaceholder:");
    Class attributed = NSClassFromString(@"NSAttributedString");
    if (!text || !color || !attributed || ![field respondsToSelector:setter])
        return;
    NSDictionary *attributes = [NSDictionary dictionaryWithObject:color forKey:@"NSColor"];
    id string = [[[attributed alloc] performSelector:NSSelectorFromString(@"initWithString:attributes:") withObject:text withObject:attributes] autorelease];
    [field performSelector:setter withObject:string];
}

/* the text of an address field in two colors: head in the color of the field, tail (a page title after a slash) in the color of a hint. ios 5 has no
   attributed text in a field and gets the head alone, which is the address and nothing else. the keys are the literal strings of the ios 6 constants,
   a field that is edited takes plain text again (the caller sets text) */
static inline void W6SetAddressText(UITextField *field, NSString *head, NSString *tail, UIColor *headColor, UIColor *tailColor) {
    SEL setter = NSSelectorFromString(@"setAttributedText:");
    Class attributed = NSClassFromString(@"NSMutableAttributedString");
    if (![tail length] || !attributed || !field.font || ![field respondsToSelector:setter]) {
        field.text = head;
        return;
    }
    NSString *text = [NSString stringWithFormat:@"%@ / %@", head, tail];
    id string = [[[attributed alloc] performSelector:NSSelectorFromString(@"initWithString:") withObject:text] autorelease];
    NSRange all = NSMakeRange(0, [text length]);
    NSRange rest = NSMakeRange([head length], [text length] - [head length]);
    SEL add = NSSelectorFromString(@"addAttribute:value:range:");
    NSMethodSignature *signature = [string methodSignatureForSelector:add];
    if (!signature) {
        field.text = head;
        return;
    }
    void (^apply)(NSString *, id, NSRange) = ^(NSString *key, id value, NSRange range) {
        NSInvocation *call = [NSInvocation invocationWithMethodSignature:signature];
        [call setTarget:string];
        [call setSelector:add];
        [call setArgument:&key atIndex:2];
        [call setArgument:&value atIndex:3];
        [call setArgument:&range atIndex:4];
        [call invoke];
    };
    apply(@"NSFont", field.font, all);
    apply(@"NSColor", headColor, all);
    apply(@"NSColor", tailColor, rest);
    [field performSelector:setter withObject:string];
}

/* ios 10 with the rotation lock opens a root screen in portrait, so it follows the way the device is held */
static inline UIInterfaceOrientation W6RootOrientation(void) {
    UIDeviceOrientation held = [[UIDevice currentDevice] orientation];
    BOOL pad = UI_USER_INTERFACE_IDIOM() == UIUserInterfaceIdiomPad;
    if (held == UIDeviceOrientationLandscapeLeft)
        return UIInterfaceOrientationLandscapeRight;
    if (held == UIDeviceOrientationLandscapeRight)
        return UIInterfaceOrientationLandscapeLeft;
    if (held == UIDeviceOrientationPortrait || (pad && held == UIDeviceOrientationPortraitUpsideDown))
        return (UIInterfaceOrientation)held;
    return [[UIApplication sharedApplication] statusBarOrientation];
}

/* the same in the degrees of window.orientation */
static inline int W6PageDegrees(void) {
    switch ([[UIApplication sharedApplication] statusBarOrientation]) {
    case UIInterfaceOrientationLandscapeRight: return 90;
    case UIInterfaceOrientationLandscapeLeft: return -90;
    case UIInterfaceOrientationPortraitUpsideDown: return 180;
    default: return 0;
    }
}

/* a presented screen follows the window, its default is portrait */
static inline UIInterfaceOrientation W6PresentedOrientation(void) {
    return [[UIApplication sharedApplication] statusBarOrientation];
}
