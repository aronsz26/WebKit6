#import "W6WebClip.h"
#import "../safari/W6Safari.h"
#include "websix_icons.h"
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
    static const char script[] = "(function(){var m=Object.create(null),i=[],s=[],a=document.getElementsByTagName('meta');"
        "for(var j=0;j<a.length&&j<128;j++){var e=a[j],n=e.name.toLowerCase();"
        "if(n&&n.length<=128&&!(n in m)&&e.hasAttribute('content')&&e.content.length<=1024)m[n]=e.content}"
        "a=document.getElementsByTagName('link');"
        "for(j=0;j<a.length&&j<128;j++){e=a[j];if(!e.hasAttribute('href')||e.href.length>=2048||!/^https?:/i.test(e.href))continue;"
        "var r=' '+e.rel.toLowerCase().replace(/[\\t\\n\\f\\r ]+/g,' ')+' ',sizes=e.getAttribute('sizes')||'';"
        "if(/ apple-touch-icon(-precomposed)? /.test(r)){if(i.length<8)i.push({href:e.href,sizes:sizes.length<=256?sizes:'',"
        "precomposed:/ apple-touch-icon-precomposed /.test(r)})}"
        "else if(/ apple-touch-startup-image /.test(r)&&(!e.media||matchMedia(e.media).matches))s=[{href:e.href}]}"
        "return JSON.stringify({meta:m,icons:i,starts:s})})()";
    char *text = websix_core_run_script(core, script);
    if (!text)
        return nil;
    size_t length = strnlen(text, WEBSIX_ICON_SCAN_MAX + 1);
    if (!length || length > WEBSIX_ICON_SCAN_MAX) {
        free(text);
        return nil;
    }
    NSData *data = [NSData dataWithBytesNoCopy:text length:length];
    id head = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    if (![head isKindOfClass:[NSDictionary class]] || ![[head objectForKey:@"meta"] isKindOfClass:[NSDictionary class]])
        return nil;
    for (NSString *key in @[@"icons", @"starts"]) {
        NSArray *entries = [head objectForKey:key];
        if (![entries isKindOfClass:[NSArray class]] || [entries count] > WEBSIX_ICON_LINKS_MAX)
            return nil;
        for (NSDictionary *entry in entries) {
            if (![entry isKindOfClass:[NSDictionary class]] || ![[entry objectForKey:@"href"] isKindOfClass:[NSString class]])
                return nil;
        }
    }
    return head;
}

static NSURL *W6ClipPage(id view) {
    const char *url = websix_core_url(W6ClipCore(view));
    NSString *address = url ? [NSString stringWithUTF8String:url] : nil;
    NSURL *page = address ? [NSURL URLWithString:address] : nil;
    return W6SafariHandlesURL(page) ? page : nil;
}

static NSDictionary *W6ClipFacts(id view) {
    static char key;
    websix_core *core = view ? W6ClipCore(view) : NULL;
    if (!core)
        return nil;
    // the panel asks several times, and two tabs can have the same address
    NSURL *page = W6ClipPage(view);
    unsigned navigation = websix_core_navigations(core);
    NSDictionary *cache = objc_getAssociatedObject(view, &key);
    if (cache && [[cache objectForKey:@"core"] pointerValue] == core &&
        [[cache objectForKey:@"page"] isEqual:page] && [[cache objectForKey:@"navigation"] unsignedIntValue] == navigation &&
        CACurrentMediaTime() - [[cache objectForKey:@"time"] doubleValue] < 1)
        return [cache objectForKey:@"facts"];
    NSDictionary *facts = page ? W6ReadHead(core) : nil;
    if (!facts || navigation != websix_core_navigations(core) || ![page isEqual:W6ClipPage(view)]) {
        objc_setAssociatedObject(view, &key, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        return [NSDictionary dictionary];
    }
    cache = @{ @"core": [NSValue valueWithPointer:core], @"page": page, @"navigation": @(navigation),
               @"time": @(CACurrentMediaTime()), @"facts": facts };
    objc_setAssociatedObject(view, &key, cache, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    return facts;
}

static id W6ClipIcon(NSURL *url, BOOL precomposed, BOOL wide, CGSize size) {
    if (!W6SafariHandlesURL(url))
        return nil;
    id icon = [[[NSClassFromString(@"UIWebClipIcon") alloc] init] autorelease];
    if (![icon respondsToSelector:@selector(setUrl:)] || ![icon respondsToSelector:@selector(setPrecomposed:)] ||
        ![icon respondsToSelector:@selector(setSiteWide:)] || ![icon respondsToSelector:@selector(setBestSize:)])
        return nil;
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
        NSString *sizes = [entry objectForKey:@"sizes"];
        NSNumber *precomposed = [entry objectForKey:@"precomposed"];
        if (![sizes isKindOfClass:[NSString class]] || ![precomposed isKindOfClass:[NSNumber class]])
            continue;
        unsigned width, height;
        websix_icon_size([sizes UTF8String], &width, &height);
        CGSize size = width ? CGSizeMake(width, height) : CGSizeMake(57, 57);
        id icon = W6ClipIcon(url, [precomposed boolValue], NO, size);
        if (icon)
            [icons addObject:icon];
    }
    for (int precomposed = 0; precomposed < 2 && page; ++precomposed) {
        NSString *path = precomposed ? @"/apple-touch-icon-precomposed.png" : @"/apple-touch-icon.png";
        id icon = W6ClipIcon([[NSURL URLWithString:path relativeToURL:page] absoluteURL], precomposed, YES, CGSizeZero);
        if (icon)
            [icons addObject:icon];
    }
    return icons;
}
static id (*old_clipMeta)(id, SEL, NSString *, id);
static id new_clipMeta(id self, SEL _cmd, NSString *name, id view) {
    NSDictionary *facts = W6ClipFacts(view);
    if (!facts)
        return old_clipMeta(self, _cmd, name, view);
    id value = name ? [[facts objectForKey:@"meta"] objectForKey:[name lowercaseString]] : nil;
    return [value isKindOfClass:[NSString class]] ? value : nil;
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
    if (![self respondsToSelector:@selector(setIcons:)] || ![self respondsToSelector:@selector(setStartupImageURL:)] ||
        ![self respondsToSelector:@selector(requestCustomIconUpdate)]) {
        old_clipMedia(self, _cmd, view);
        return;
    }
    [self setIcons:W6ClipIcons(facts, W6ClipPage(view))];
    NSString *start = [[[facts objectForKey:@"starts"] lastObject] objectForKey:@"href"];
    NSURL *url = start ? [NSURL URLWithString:start] : nil;
    [self setStartupImageURL:W6SafariHandlesURL(url) ? url : nil];
    // the clip fetches them itself and tells the panel
    [self requestCustomIconUpdate];
    if (W6SafariHandlesURL(url) && [self respondsToSelector:@selector(requestCustomPortraitStartupImageUpdate)])
        [self requestCustomPortraitStartupImageUpdate];
}

static IMP W6Hook(Class type, SEL message, IMP replacement) {
    Method method = class_getInstanceMethod(type, message);
    if (!method) {
        NSLog(@"webkit6: UIWebClip has no %@", NSStringFromSelector(message));
        return NULL;
    }
    IMP old = method_getImplementation(method);
    if (!class_addMethod(type, message, replacement, method_getTypeEncoding(method)))
        method_setImplementation(method, replacement);
    return old;
}
void W6WebClipStart(websix_core *(*core_of)(id view), BOOL fetches) {
    Class type = NSClassFromString(@"UIWebClip");
    W6ClipCore = core_of;
    W6ClipFetches = fetches;
    old_clipMedia = (__typeof__(old_clipMedia))W6Hook(type, @selector(updateCustomMediaLocationsFromWebDocumentView:), (IMP)new_clipMedia);
    old_clipMeta = (__typeof__(old_clipMeta))W6Hook(object_getClass(type), @selector(_contentForMetaName:inWebDocumentView:), (IMP)new_clipMeta);
    old_clipIcons = (__typeof__(old_clipIcons))W6Hook(object_getClass(type), @selector(webClipIconsForWebDocumentView:), (IMP)new_clipIcons);
}
