#import "W6WebClip.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>

static websix_core *(*W6ClipCore)(id view);
static BOOL W6ClipFetches;

@interface NSObject (W6WebClip)
- (void)setUrl:(NSURL *)url;
- (void)setPrecomposed:(BOOL)precomposed;
- (void)setSiteWide:(BOOL)wide;
- (void)setBestSize:(CGSize)size;
- (void)setIcons:(NSArray *)icons;
- (void)setStartupImageURL:(NSURL *)url;
- (void)requestCustomIconUpdate;
- (void)requestCustomPortraitStartupImageUpdate;
@end

static NSDictionary *W6ReadHead(websix_core *core) {
    static const char script[] = "(function(){var m={},i=[],s=[];"
        "[].forEach.call(document.querySelectorAll('meta[name][content]'),function(e){var n=e.name.toLowerCase();if(!(n in m))m[n]=e.content});"
        "[].forEach.call(document.querySelectorAll('link[rel][href]'),function(e){var r=' '+e.rel.toLowerCase().replace(/[\\t\\n\\f\\r ]+/g,' ')+' ',x={href:e.href,sizes:e.getAttribute('sizes')||'',precomposed:/ apple-touch-icon-precomposed /.test(r)};"
        "if(!/^https?:/.test(e.href))return;if(/ apple-touch-icon(-precomposed)? /.test(r))i.push(x);"
        "else if(/ apple-touch-startup-image /.test(r)&&(!e.media||matchMedia(e.media).matches))s.push(x)});"
        "return JSON.stringify({meta:m,icons:i,starts:s})})()";
    char *text = websix_core_run_script(core, script);
    if (!text)
        return nil;
    NSData *data = [NSData dataWithBytes:text length:strlen(text)];
    free(text);
    id head = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    return [head isKindOfClass:[NSDictionary class]] ? head : nil;
}
/* "meta" by name in small letters, "icons" and "starts" with href, sizes and precomposed. nil when the view is not ours */
static NSDictionary *W6ClipFacts(id view) {
    // it is asked for half a dozen values in a row
    static NSDictionary *facts;
    static CFTimeInterval taken;
    websix_core *core = view ? W6ClipCore(view) : NULL;
    if (!core)
        return nil;
    if (!facts || CACurrentMediaTime() - taken > 1) {
        [facts release];
        NSDictionary *now = W6ReadHead(core);
        facts = [(now ? now : [NSDictionary dictionary]) retain];
        taken = CACurrentMediaTime();
    }
    return facts;
}
static NSURL *W6ClipPage(id view) {
    const char *url = websix_core_url(W6ClipCore(view));
    return url ? [NSURL URLWithString:[NSString stringWithUTF8String:url]] : nil;
}
static id W6ClipIcon(NSURL *url, BOOL precomposed, BOOL wide, CGSize size) {
    id icon = [[[NSClassFromString(@"UIWebClipIcon") alloc] init] autorelease];
    [icon setUrl:url];
    [icon setPrecomposed:precomposed];
    [icon setSiteWide:wide];
    [icon setBestSize:size];
    return icon;
}
static NSArray *W6ClipIcons(NSDictionary *facts, NSURL *page) {
    NSMutableArray *icons = [NSMutableArray array];
    for (NSDictionary *entry in [facts objectForKey:@"icons"]) {
        NSURL *url = [NSURL URLWithString:[entry objectForKey:@"href"]];
        // the largest of the sizes, and the 57 points of the first iphone without one
        CGSize best = CGSizeZero;
        for (NSString *one in [[entry objectForKey:@"sizes"] componentsSeparatedByString:@" "]) {
            NSArray *sides = [[one lowercaseString] componentsSeparatedByString:@"x"];
            if ([sides count] == 2 && [[sides objectAtIndex:0] floatValue] > best.width)
                best = CGSizeMake([[sides objectAtIndex:0] floatValue], [[sides objectAtIndex:1] floatValue]);
        }
        if (url)
            [icons addObject:W6ClipIcon(url, [[entry objectForKey:@"precomposed"] boolValue], NO, best.width > 0 ? best : CGSizeMake(57, 57))];
    }
    for (int precomposed = 0; precomposed < 2 && page; ++precomposed)
        [icons addObject:W6ClipIcon([[NSURL URLWithString:precomposed ? @"/apple-touch-icon-precomposed.png" : @"/apple-touch-icon.png" relativeToURL:page] absoluteURL], precomposed, YES, CGSizeZero)];
    return icons;
}
static id (*old_clipMeta)(id, SEL, NSString *, id);
static id new_clipMeta(id self, SEL _cmd, NSString *name, id view) {
    NSDictionary *facts = W6ClipFacts(view);
    return facts ? [[facts objectForKey:@"meta"] objectForKey:[name lowercaseString]] : old_clipMeta(self, _cmd, name, view);
}
static id (*old_clipIcons)(id, SEL, id);
static id new_clipIcons(id self, SEL _cmd, id view) {
    NSDictionary *facts = W6ClipFacts(view);
    return facts ? W6ClipIcons(facts, W6ClipPage(view)) : old_clipIcons(self, _cmd, view);
}
static void (*old_clipMedia)(id, SEL, id);
static void new_clipMedia(id self, SEL _cmd, id view) {
    NSDictionary *facts = W6ClipFacts(view);
    if (!facts) {
        old_clipMedia(self, _cmd, view);
        return;
    }
    if (!W6ClipFetches)
        return;
    [self setIcons:W6ClipIcons(facts, W6ClipPage(view))];
    NSString *start = [[[facts objectForKey:@"starts"] lastObject] objectForKey:@"href"];
    [self setStartupImageURL:start ? [NSURL URLWithString:start] : nil];
    // the clip fetches them itself and tells the panel
    [self requestCustomIconUpdate];
    if (start)
        [self requestCustomPortraitStartupImageUpdate];
}

static IMP W6Hook(Class type, SEL message, IMP replacement) {
    Method method = class_getInstanceMethod(type, message);
    if (!method)
        NSLog(@"webkit6: UIWebClip has no %@", NSStringFromSelector(message));
    return method ? method_setImplementation(method, replacement) : NULL;
}
void W6WebClipStart(websix_core *(*core_of)(id view), BOOL fetches) {
    Class type = NSClassFromString(@"UIWebClip");
    W6ClipCore = core_of;
    W6ClipFetches = fetches;
    old_clipMedia = (__typeof__(old_clipMedia))W6Hook(type, @selector(updateCustomMediaLocationsFromWebDocumentView:), (IMP)new_clipMedia);
    old_clipMeta = (__typeof__(old_clipMeta))W6Hook(object_getClass(type), @selector(_contentForMetaName:inWebDocumentView:), (IMP)new_clipMeta);
    old_clipIcons = (__typeof__(old_clipIcons))W6Hook(object_getClass(type), @selector(webClipIconsForWebDocumentView:), (IMP)new_clipIcons);
}
