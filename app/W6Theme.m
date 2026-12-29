#import "W6Theme.h"
#import "W6Compat.h"
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/QuartzCore.h>
#import "W6Settings.h"
#import "W6Motion.h"
#import "W6Classic.h"
#include <dlfcn.h>

static UIColor *W6RGB(int r, int g, int b) {
    return [UIColor colorWithRed:r / 255.0f green:g / 255.0f blue:b / 255.0f alpha:1];
}

@interface W6SelectionView : UIView {
    UIView *_pill;
}
- (void)applyTheme;
@end

@implementation W6SelectionView
- (id)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    self.backgroundColor = [UIColor clearColor];
    _pill = [[UIView alloc] initWithFrame:CGRectZero];
    [self addSubview:_pill];
    return self;
}
- (void)applyTheme { _pill.backgroundColor = [W6Theme stateColor]; }
- (void)layoutSubviews {
    [super layoutSubviews];
    CGRect frame = CGRectInset(self.bounds, 8, 2);
    _pill.frame = frame;
    _pill.layer.cornerRadius = [W6Theme isFlat] ? 8 : MIN(frame.size.height / 2, (CGFloat)18);
}
- (void)dealloc {
    [_pill release];
    [super dealloc];
}
@end

@implementation W6Theme

// each color follows the chosen theme, the private session has a purple palette of its own over all of them.
// the private accent screen shows it in a normal session too, so the person sees what they pick
static BOOL W6PreviewsPrivate = NO;

static BOOL W6PaletteIsPrivate(void) {
    return [W6Settings incognito] || W6PreviewsPrivate;
}

static UIColor *W6Pick(UIColor *light, UIColor *dark, UIColor *black, UIColor *incognito) {
    if (W6PaletteIsPrivate())
        return incognito;
    switch ([W6Settings theme]) {
    case W6ThemeDark: return dark;
    case W6ThemeBlack: return black;
    default: return light;
    }
}

// the tonal Material You palette of exteria: a surface for pages and lists, a container for bars, a higher
// one for fields, one purple accent. black keeps pure black grounds, the private session is the deep purple
// of Firefox private mode. an accent turns hue, saturation and (for grounds only) brightness, greys of black
// stay grey
static UIColor *W6Tint(UIColor *color, BOOL dim) {
    websix_accent accent;
    BOOL isPrivate = W6PaletteIsPrivate();
    if (isPrivate ? ![W6Settings customPrivateAccent:&accent] : ![W6Settings customAccent:&accent])
        return color;
    CGFloat c[4] = { 0, 0, 0, 1 };
    if (![color getRed:&c[0] green:&c[1] blue:&c[2] alpha:&c[3]])
        return color;
    float r = (float)c[0], g = (float)c[1], b = (float)c[2];
    // the private palette is measured from its own purple, 269 degrees, and not from the 286 of the normal one
    websix_accent_turn_about(&accent, isPrivate ? WEBSIX_PRIVATE_PALETTE_HUE : WEBSIX_ACCENT_PALETTE_HUE, dim ? 1 : 0, &r, &g, &b);
    return [UIColor colorWithRed:r green:g blue:b alpha:c[3]];
}

+ (BOOL)isClassic { return [W6Settings design] == W6DesignClassic; }
+ (BOOL)isFlat { return [W6Settings design] == W6DesignFlat; }
+ (BOOL)isFloatingBar { return [W6Settings design] == W6DesignModern; }

static UIColor *W6Grey(UIColor *light, UIColor *dark, UIColor *black, UIColor *incognito, BOOL dim);

+ (UIColor *)screenColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0xf2, 0xf2, 0xf7), W6RGB(0x0d, 0x0d, 0x10), W6RGB(0, 0, 0), W6RGB(0x16, 0x07, 0x29), YES);
    return [self isClassic] ? [self linenColor] : [self surfaceColor];
}

+ (UIColor *)linenColor {
    UIImage *tile = [UIImage imageNamed:[self isDark] ? @"linen-dark" : @"linen-light"];
    // a missing tile would leave the page without a ground, the flat color takes its place
    return tile ? [UIColor colorWithPatternImage:tile] : [self surfaceColor];
}

// the classic design keeps the greys of the old system for its grounds, lists and fields, and the accent only on bars and
// keys. the private session keeps its purple
static UIColor *W6Grey(UIColor *light, UIColor *dark, UIColor *black, UIColor *incognito, BOOL dim) {
    if (W6PaletteIsPrivate())
        return W6Tint(incognito, dim);
    switch ([W6Settings theme]) {
    case W6ThemeDark: return dark;
    case W6ThemeBlack: return black;
    default: return light;
    }
}

// the bar is the gradient of the accent, the flat colors that meet it (the window behind the bars, the strip under the status
// bar) are its middle
+ (UIColor *)toolbarColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0xf9, 0xf9, 0xfb), W6RGB(0x1d, 0x1c, 0x22), W6RGB(0x0a, 0x0a, 0x0c), W6RGB(0x2b, 0x10, 0x48), YES);
    if ([self isClassic])
        return [W6Classic barMidColor];
    // the floating bars have no ground of their own: the page shows through the gaps around the pill and the keys
    if ([self isFloatingBar])
        return [self surfaceColor];
    return W6Tint(W6Pick(W6RGB(0xf5, 0xf1, 0xfb), W6RGB(0x1b, 0x17, 0x28), W6RGB(0, 0, 0), W6RGB(0x2b, 0x10, 0x48)), YES);
}
+ (UIColor *)fieldColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0xe7, 0xe7, 0xed), W6RGB(0x2f, 0x2e, 0x36), W6RGB(0x1c, 0x1c, 0x20), W6RGB(0x3d, 0x1d, 0x66), YES);
    if ([self isClassic])
        return W6Grey(W6RGB(0xff, 0xff, 0xff), W6RGB(0x38, 0x3a, 0x40), W6RGB(0x2c, 0x2c, 0x2e), W6RGB(0x3d, 0x1d, 0x66), YES);
    return W6Tint(W6Pick(W6RGB(0xea, 0xe4, 0xf5), W6RGB(0x2b, 0x27, 0x3e), W6RGB(28, 28, 30), W6RGB(0x3d, 0x1d, 0x66)), YES);
}
// the address pill: the floating bar draws it white (lighter than the cards) over the page ground, the other bars use the color of the fields.
// the switches and the fields of dialogs keep the field color, white would vanish on the light ground
+ (UIColor *)addressFieldColor {
    if ([self isFloatingBar])
        return W6Tint(W6Pick(W6RGB(0xff, 0xff, 0xff), W6RGB(0x2b, 0x27, 0x3e), W6RGB(28, 28, 30), W6RGB(0x3d, 0x1d, 0x66)), YES);
    return [self fieldColor];
}
+ (UIColor *)textColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0x14, 0x14, 0x18), W6RGB(0xf4, 0xf4, 0xf8), W6RGB(255, 255, 255), W6RGB(0xf6, 0xef, 0xff), NO);
    if ([self isClassic])
        return W6Grey(W6RGB(0x1d, 0x1f, 0x24), W6RGB(0xf1, 0xf2, 0xf5), W6RGB(255, 255, 255), W6RGB(0xf6, 0xef, 0xff), NO);
    return W6Tint(W6Pick(W6RGB(0x1d, 0x19, 0x2b), W6RGB(0xf0, 0xee, 0xf8), W6RGB(255, 255, 255), W6RGB(0xf6, 0xef, 0xff)), NO);
}
+ (UIColor *)subtleTextColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0x80, 0x80, 0x8a), W6RGB(0x9d, 0x9d, 0xa8), W6RGB(152, 152, 157), W6RGB(0xc9, 0xb4, 0xea), NO);
    if ([self isClassic])
        return W6Grey(W6RGB(0x6b, 0x6f, 0x78), W6RGB(0x9b, 0x9e, 0xa8), W6RGB(152, 152, 157), W6RGB(0xc9, 0xb4, 0xea), NO);
    return W6Tint(W6Pick(W6RGB(0x65, 0x5a, 0x7a), W6RGB(0xb0, 0xaa, 0xc4), W6RGB(152, 152, 157), W6RGB(0xc9, 0xb4, 0xea)), NO);
}
+ (UIColor *)barInkColor { return [self isClassic] ? [W6Classic inkColor] : [self textColor]; }
// the light theme shows the chosen color as it is, the dark ones turn their lighter accent to its hue and
// saturation to keep contrast
+ (UIColor *)accentColor {
    websix_accent accent;
    if (!W6PaletteIsPrivate() && [W6Settings theme] == W6ThemeLight && [W6Settings customAccent:&accent]) {
        float r, g, b;
        websix_accent_rgb(&accent, &r, &g, &b);
        return [UIColor colorWithRed:r green:g blue:b alpha:1];
    }
    return W6Tint(W6Pick(W6RGB(0xa4, 0x4b, 0xbe), W6RGB(0xac, 0x62, 0xde), W6RGB(0xb9, 0x78, 0xe6), W6RGB(0xd9, 0xb8, 0xff)), NO);
}
+ (UIColor *)separatorColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0xc9, 0xc9, 0xd0), W6RGB(0x3a, 0x39, 0x42), W6RGB(0x2c, 0x2c, 0x30), W6RGB(0x4a, 0x28, 0x73), YES);
    if ([self isClassic])
        return W6Grey(W6RGB(0xc6, 0xc9, 0xd0), W6RGB(0x14, 0x15, 0x18), W6RGB(0x2c, 0x2c, 0x2e), W6RGB(0x4a, 0x28, 0x73), YES);
    return W6Tint(W6Pick(W6RGB(0xde, 0xd8, 0xe8), W6RGB(0x3a, 0x34, 0x4c), W6RGB(44, 44, 46), W6RGB(0x4a, 0x28, 0x73)), YES);
}
+ (UIColor *)surfaceColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0xff, 0xff, 0xff), W6RGB(0x16, 0x16, 0x1a), W6RGB(0, 0, 0), W6RGB(0x1f, 0x0b, 0x38), YES);
    if ([self isClassic])
        return W6Grey(W6RGB(0xe6, 0xe8, 0xec), W6RGB(0x1c, 0x1d, 0x21), W6RGB(0, 0, 0), W6RGB(0x1f, 0x0b, 0x38), YES);
    return W6Tint(W6Pick(W6RGB(0xfb, 0xfa, 0xfe), W6RGB(0x15, 0x12, 0x1f), W6RGB(0, 0, 0), W6RGB(0x1f, 0x0b, 0x38)), YES);
}
+ (UIColor *)cardColor {
    if ([self isFlat])
        return W6Grey(W6RGB(0xff, 0xff, 0xff), W6RGB(0x23, 0x23, 0x29), W6RGB(0x1c, 0x1c, 0x20), W6RGB(0x33, 0x16, 0x52), YES);
    if ([self isClassic])
        return W6Grey(W6RGB(0xff, 0xff, 0xff), W6RGB(0x2b, 0x2c, 0x31), W6RGB(0x1c, 0x1c, 0x1e), W6RGB(0x33, 0x16, 0x52), YES);
    return W6Tint(W6Pick(W6RGB(0xf1, 0xec, 0xf8), W6RGB(0x23, 0x1f, 0x32), W6RGB(0x1c, 0x1c, 0x1e), W6RGB(0x33, 0x16, 0x52)), YES);
}
// the pill behind a pressed or selected control: the accent over the surface at a fifth
+ (UIColor *)stateColor { return [[self accentColor] colorWithAlphaComponent:0.2f]; }
+ (UIColor *)scrimColor { return [UIColor colorWithWhite:0 alpha:0.4f]; }

+ (CGFloat)cardRadius { return [self isFlat] ? 12 : [self isClassic] ? 10 : 20; }
+ (CGFloat)sheetRadius { return [self isFlat] ? 14 : [self isClassic] ? 10 : 28; }

+ (CGFloat)textScale {
    CGFloat zoom = (CGFloat)[W6Settings textZoom] / 100;
    return MIN((CGFloat)1.3, MAX((CGFloat)0.85, 1 + (zoom - 1) * (CGFloat)0.65));
}

// half points keep the text sharp on a screen of two or three pixels to the point and make the steps of the setting show
+ (UIFont *)systemFontOfSize:(CGFloat)size { return [UIFont systemFontOfSize:round(size * [self textScale] * 2) / 2]; }
+ (UIFont *)boldSystemFontOfSize:(CGFloat)size { return [UIFont boldSystemFontOfSize:round(size * [self textScale] * 2) / 2]; }

+ (BOOL)isDark { return W6PaletteIsPrivate() || [W6Settings theme] != W6ThemeLight; }

+ (BOOL)isPad {
    return [[UIDevice currentDevice] userInterfaceIdiom] == UIUserInterfaceIdiomPad;
}

// icons of Firefox for Android (MPL 2.0, app/icons/ui, made by tools/make_ui_icons.py), one 96 pixel mask per
// glyph, flat in the bundle
static NSString *W6IconFile(W6Icon icon) {
    static NSString *const names[] = {
        @"w6-back", @"w6-forward", @"w6-chevron", @"w6-reload", @"w6-close", @"w6-menu", @"w6-lock", @"w6-search", @"w6-star", @"w6-star-filled",
        @"w6-plus", @"w6-close", @"w6-bookmarks", @"w6-history", @"w6-tabs", @"w6-shield", @"w6-settings", @"w6-play", @"w6-pause", @"w6-download",
        @"w6-incognito", @"w6-copy", @"w6-check", @"w6-delete", @"w6-language", @"w6-palette", @"w6-text-size", @"w6-cookie", @"w6-sweep",
        @"w6-code", @"w6-speed", @"w6-animation", @"w6-font", @"w6-info", @"w6-desktop", @"w6-arrow-up", @"w6-arrow-down",
        @"w6-share", @"w6-tab-new", @"w6-image", @"w6-link", @"w6-translate", @"w6-swap",
        @"w6-hardware", @"w6-bug-report", @"w6-terminal", @"w6-receipt-long", @"w6-bolt", @"w6-memory", @"w6-brush"
    };
    return names[icon];
}

static CGImageRef W6IconMask(W6Icon icon) {
    static NSMutableDictionary *masks;
    if (!masks)
        masks = [[NSMutableDictionary alloc] init];
    NSString *name = W6IconFile(icon);
    UIImage *mask = [masks objectForKey:name];
    if (!mask) {
        mask = [UIImage imageWithContentsOfFile:[[NSBundle mainBundle] pathForResource:name ofType:@"png"]];
        if (!mask) {
            NSLog(@"webkit6: icon %@ is missing from the bundle", name);
            return NULL;
        }
        [masks setObject:mask forKey:name];
    }
    return mask.CGImage;
}

// the mask is a glyph in the alpha channel, clipping to it fills the color through the glyph only
static UIImage *W6TintedMask(CGImageRef mask, CGFloat size, UIColor *color, void (^extra)(CGContextRef)) {
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(size, size), NO, 0);
    CGContextRef context = UIGraphicsGetCurrentContext();
    CGContextSaveGState(context);
    CGContextTranslateCTM(context, 0, size);
    CGContextScaleCTM(context, 1, -1);
    CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
    CGContextClipToMask(context, CGRectMake(0, 0, size, size), mask);
    CGContextSetFillColorWithColor(context, color.CGColor);
    CGContextFillRect(context, CGRectMake(0, 0, size, size));
    CGContextRestoreGState(context);
    if (extra)
        extra(context);
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return image;
}

+ (UIImage *)icon:(W6Icon)icon size:(CGFloat)size color:(UIColor *)color {
    static NSMutableDictionary *cache;
    if (!cache)
        cache = [[NSMutableDictionary alloc] init];
    CGFloat red = 0, green = 0, blue = 0, alpha = 0;
    [color getRed:&red green:&green blue:&blue alpha:&alpha];
    NSString *key = [NSString stringWithFormat:@"%d-%.0f-%.2f-%.2f-%.2f-%.2f", (int)icon, size, red, green, blue, alpha];
    UIImage *cached = [cache objectForKey:key];
    if (cached)
        return cached;
    CGImageRef mask = W6IconMask(icon);
    if (!mask)
        return nil;
    UIImage *image = W6TintedMask(mask, size, color, nil);
    if (image)
        [cache setObject:image forKey:key];
    return image;
}

// the thin outline glyphs of the bars of ios 7, drawn on the 24 point grid of the masks. a glyph that is not drawn here keeps the
// mask of the bundle
static UIBezierPath *W6Stroke(CGFloat s, CGFloat x0, CGFloat y0, CGFloat x1, CGFloat y1) {
    UIBezierPath *path = [UIBezierPath bezierPath];
    [path moveToPoint:CGPointMake(x0 * s, y0 * s)];
    [path addLineToPoint:CGPointMake(x1 * s, y1 * s)];
    return path;
}

static BOOL W6DrawFlatGlyph(W6Icon icon, CGFloat s, UIColor *color) {
    NSMutableArray *strokes = [NSMutableArray array];
    NSMutableArray *fills = [NSMutableArray array];
    CGFloat width = 1.5f * s;
    switch (icon) {
    case W6IconBack:
    case W6IconForward: {
        UIBezierPath *path = [UIBezierPath bezierPath];
        CGFloat x = icon == W6IconBack ? 15 : 9, tip = icon == W6IconBack ? 8 : 16;
        [path moveToPoint:CGPointMake(x * s, 4.5f * s)];
        [path addLineToPoint:CGPointMake(tip * s, 12 * s)];
        [path addLineToPoint:CGPointMake(x * s, 19.5f * s)];
        [strokes addObject:path];
        width = 2 * s;
        break;
    }
    case W6IconArrowUp:
    case W6IconArrowDown: {
        UIBezierPath *path = [UIBezierPath bezierPath];
        CGFloat from = icon == W6IconArrowUp ? 15 : 9, tip = icon == W6IconArrowUp ? 8.5f : 15.5f;
        [path moveToPoint:CGPointMake(5 * s, from * s)];
        [path addLineToPoint:CGPointMake(12 * s, tip * s)];
        [path addLineToPoint:CGPointMake(19 * s, from * s)];
        [strokes addObject:path];
        width = 2 * s;
        break;
    }
    case W6IconShare: {
        UIBezierPath *tray = [UIBezierPath bezierPath];
        [tray moveToPoint:CGPointMake(8.5f * s, 9.5f * s)];
        [tray addLineToPoint:CGPointMake(6 * s, 9.5f * s)];
        [tray addLineToPoint:CGPointMake(6 * s, 20 * s)];
        [tray addLineToPoint:CGPointMake(18 * s, 20 * s)];
        [tray addLineToPoint:CGPointMake(18 * s, 9.5f * s)];
        [tray addLineToPoint:CGPointMake(15.5f * s, 9.5f * s)];
        UIBezierPath *arrow = [UIBezierPath bezierPath];
        [arrow moveToPoint:CGPointMake(8.5f * s, 6.5f * s)];
        [arrow addLineToPoint:CGPointMake(12 * s, 3 * s)];
        [arrow addLineToPoint:CGPointMake(15.5f * s, 6.5f * s)];
        [strokes addObject:tray];
        [strokes addObject:arrow];
        [strokes addObject:W6Stroke(s, 12, 3, 12, 14.5f)];
        break;
    }
    case W6IconMenu:
        for (int i = 0; i < 3; ++i)
            [fills addObject:[UIBezierPath bezierPathWithOvalInRect:CGRectMake((5 + 7 * i - 1.7f) * s, (12 - 1.7f) * s, 3.4f * s, 3.4f * s)]];
        break;
    case W6IconClose:
        [strokes addObject:W6Stroke(s, 6.5f, 6.5f, 17.5f, 17.5f)];
        [strokes addObject:W6Stroke(s, 17.5f, 6.5f, 6.5f, 17.5f)];
        width = 1.7f * s;
        break;
    case W6IconPlus:
        [strokes addObject:W6Stroke(s, 12, 5, 12, 19)];
        [strokes addObject:W6Stroke(s, 5, 12, 19, 12)];
        width = 1.7f * s;
        break;
    case W6IconSearch: {
        [strokes addObject:[UIBezierPath bezierPathWithOvalInRect:CGRectMake(4.5f * s, 4.5f * s, 11 * s, 11 * s)]];
        [strokes addObject:W6Stroke(s, 13.5f, 13.5f, 19.5f, 19.5f)];
        break;
    }
    case W6IconLock: {
        UIBezierPath *shackle = [UIBezierPath bezierPath];
        [shackle moveToPoint:CGPointMake(8.5f * s, 10.5f * s)];
        [shackle addLineToPoint:CGPointMake(8.5f * s, 8 * s)];
        [shackle addArcWithCenter:CGPointMake(12 * s, 8 * s) radius:3.5f * s startAngle:(CGFloat)M_PI endAngle:0 clockwise:YES];
        [shackle addLineToPoint:CGPointMake(15.5f * s, 10.5f * s)];
        [strokes addObject:shackle];
        [fills addObject:[UIBezierPath bezierPathWithRoundedRect:CGRectMake(6 * s, 10.5f * s, 12 * s, 9.5f * s) cornerRadius:2 * s]];
        break;
    }
    case W6IconStar:
    case W6IconStarFilled: {
        UIBezierPath *star = [UIBezierPath bezierPath];
        for (int i = 0; i < 10; ++i) {
            CGFloat angle = (CGFloat)M_PI * (-0.5f + i / 5.0f), radius = (i % 2 ? 4.8f : 9.5f) * s;
            CGPoint point = CGPointMake(12 * s + radius * cos(angle), 12.8f * s + radius * sin(angle));
            if (i == 0)
                [star moveToPoint:point];
            else
                [star addLineToPoint:point];
        }
        [star closePath];
        if (icon == W6IconStarFilled)
            [fills addObject:star];
        [strokes addObject:star];
        break;
    }
    case W6IconBookmarks: {
        UIBezierPath *book = [UIBezierPath bezierPath];
        [book moveToPoint:CGPointMake(12 * s, 6.5f * s)];
        [book addCurveToPoint:CGPointMake(3 * s, 5 * s) controlPoint1:CGPointMake(9.5f * s, 4.8f * s) controlPoint2:CGPointMake(6 * s, 4.6f * s)];
        [book addLineToPoint:CGPointMake(3 * s, 18 * s)];
        [book addCurveToPoint:CGPointMake(12 * s, 19.5f * s) controlPoint1:CGPointMake(6.5f * s, 17.6f * s) controlPoint2:CGPointMake(9.8f * s, 17.9f * s)];
        [book addCurveToPoint:CGPointMake(21 * s, 18 * s) controlPoint1:CGPointMake(14.2f * s, 17.9f * s) controlPoint2:CGPointMake(17.5f * s, 17.6f * s)];
        [book addLineToPoint:CGPointMake(21 * s, 5 * s)];
        [book addCurveToPoint:CGPointMake(12 * s, 6.5f * s) controlPoint1:CGPointMake(18 * s, 4.6f * s) controlPoint2:CGPointMake(14.5f * s, 4.8f * s)];
        [strokes addObject:book];
        [strokes addObject:W6Stroke(s, 12, 6.5f, 12, 19.5f)];
        break;
    }
    default:
        return NO;
    }
    [color setStroke];
    [color setFill];
    for (UIBezierPath *path in fills)
        [path fill];
    for (UIBezierPath *path in strokes) {
        path.lineWidth = width;
        path.lineCapStyle = kCGLineCapRound;
        path.lineJoinStyle = kCGLineJoinRound;
        [path stroke];
    }
    return YES;
}

// a glyph of the bars: the thin outline of ios 7 in the flat design where one is drawn, the mask of the bundle elsewhere
+ (UIImage *)chromeIcon:(W6Icon)icon size:(CGFloat)size color:(UIColor *)color {
    if (![self isFlat])
        return [self icon:icon size:size color:color];
    static NSMutableDictionary *cache;
    if (!cache)
        cache = [[NSMutableDictionary alloc] init];
    CGFloat red = 0, green = 0, blue = 0, alpha = 0;
    [color getRed:&red green:&green blue:&blue alpha:&alpha];
    NSString *key = [NSString stringWithFormat:@"%d-%.0f-%.2f-%.2f-%.2f-%.2f", (int)icon, size, red, green, blue, alpha];
    UIImage *cached = [cache objectForKey:key];
    if (cached)
        return cached;
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(size, size), NO, 0);
    BOOL drawn = W6DrawFlatGlyph(icon, size / 24, color);
    UIImage *image = drawn ? UIGraphicsGetImageFromCurrentImageContext() : nil;
    UIGraphicsEndImageContext();
    if (!drawn)
        return [self icon:icon size:size color:color];
    [cache setObject:image forKey:key];
    return image;
}

+ (UIImage *)barIcon:(W6Icon)icon size:(CGFloat)size disabled:(BOOL)disabled {
    if ([self isClassic]) {
        UIImage *glyph = [self icon:icon size:size color:disabled ? [UIColor colorWithWhite:1 alpha:0.35f] : [W6Classic inkColor]];
        return disabled ? glyph : [W6Classic stampedImage:glyph];
    }
    if ([self isFlat])
        return [self chromeIcon:icon size:size color:disabled ? [[self subtleTextColor] colorWithAlphaComponent:0.45f] : [self accentColor]];
    return [self icon:icon size:size color:disabled ? [[self subtleTextColor] colorWithAlphaComponent:0.4f] : [self textColor]];
}

// the reduced motion switch exists from ios 8, older systems have no such setting and keep the animations
+ (BOOL)animationsEnabled {
    static BOOL looked = NO;
    static BOOL (*reduced)(void) = NULL;
    if (!looked) {
        looked = YES;
        reduced = (BOOL (*)(void))dlsym(RTLD_DEFAULT, "UIAccessibilityIsReduceMotionEnabled");
    }
    return !(reduced && reduced());
}

+ (void)animate:(void (^)(void))animations completion:(void (^)(BOOL finished))completion {
    if (![self animationsEnabled]) {
        animations();
        if (completion)
            completion(YES);
        return;
    }
    [UIView animateWithDuration:0.28 delay:0
                        options:UIViewAnimationOptionCurveEaseOut | UIViewAnimationOptionBeginFromCurrentState | UIViewAnimationOptionAllowUserInteraction
                     animations:animations completion:completion];
}

+ (void)stretchImage:(UIImage *)image caps:(CGFloat)caps onView:(UIView *)view {
    CGImageRef picture = image.CGImage;
    if (!picture || view.layer.contents == (id)picture)
        return;
    CGFloat side = image.size.width, height = image.size.height;
    if (side <= 2 * caps || height <= 2 * caps)
        return;
    view.layer.contents = (id)picture;
    view.layer.contentsScale = image.scale;
    // the stretched part is the middle, a rectangle of the picture in unit coordinates
    view.layer.contentsCenter = CGRectMake(caps / side, caps / height, (side - 2 * caps) / side, (height - 2 * caps) / height);
}

@end
