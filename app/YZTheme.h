#import <UIKit/UIKit.h>
#import "YZSettings.h"

typedef enum {
    YZIconBack,
    YZIconForward,
    YZIconChevron,
    YZIconReload,
    YZIconStop,
    YZIconMenu,
    YZIconLock,
    YZIconSearch,
    YZIconStar,
    YZIconStarFilled,
    YZIconPlus,
    YZIconClose,
    YZIconBookmarks,
    YZIconHistory,
    YZIconTabs,
    YZIconShield,
    YZIconSettings,
    YZIconPlay,
    YZIconPause,
    YZIconDownload,
    YZIconIncognito,
    YZIconCopy,
    YZIconCheck,
    YZIconDelete,
    YZIconLanguage,
    YZIconPalette,
    YZIconTextSize,
    YZIconCookie,
    YZIconSweep,
    YZIconCode,
    YZIconSpeed,
    YZIconAnimation,
    YZIconFont,
    YZIconInfo,
    YZIconDesktop,
    YZIconArrowUp,
    YZIconArrowDown,
    YZIconShare,
    YZIconTabNew,
    YZIconImage,
    YZIconLink,
    YZIconTranslate,
    YZIconSwap,
    YZIconHardware,
    YZIconBugReport,
    YZIconTerminal,
    YZIconReceiptLong,
    YZIconBolt,
    YZIconMemory,
    YZIconBrush
} YZIcon;

@interface YZTheme : NSObject
/* the classic design is on: lit glossy surfaces, an accent colored bar, small corners */
+ (BOOL)isClassic;
/* the flat design: the white bars of Safari on ios 7 with a gray field and the accent on the glyphs */
+ (BOOL)isFlat;
/* the floating bar: the bars of the modern design. they take the color of the page ground and the address stands in a white pill that casts a soft
   shadow */
+ (BOOL)isFloatingBar;
/* the bars that have no star key, the flat design and the floating bar: the page is kept and dropped from the menu */
+ (UIColor *)addressFieldColor;
/* the ground of the start page in the classic design: white linen on the light theme, black linen on the dark ones, a
   tile that repeats. the modern design keeps the flat surface color */
+ (UIColor *)linenColor;
/* the ground of a screen with nothing on it but rows or a note: linen in the classic design, the surface color in the modern one */
+ (UIColor *)screenColor;
/* the ink of what stands on a bar (the top and bottom bars, the find bar, the tab strip): white in the classic design,
   the text color in the modern one */
+ (UIColor *)barInkColor;
/* a glyph for a bar: the plain icon in the modern design, white with a dark stamp under it in the classic one */
+ (UIImage *)barIcon:(YZIcon)icon size:(CGFloat)size disabled:(BOOL)disabled;
/* the fill of a pressed row or card: the field color in the modern design, a darker grey in the classic one */
+ (UIColor *)toolbarColor;
+ (UIColor *)fieldColor;
+ (UIColor *)textColor;
+ (UIColor *)subtleTextColor;
+ (UIColor *)accentColor;
+ (UIColor *)separatorColor;
/* the ground of a page or a list: white in the light theme */
+ (UIColor *)surfaceColor;
/* the pill behind a pressed or selected control */
+ (UIColor *)stateColor;
/* the container of a row in the settings, a little off the surface it lies on */
+ (UIColor *)cardColor;
/* what dims the page under a sheet */
+ (UIColor *)scrimColor;
/* the corners of Material 3: cards of the tab tray, tiles of the home page, the top of a sheet */
+ (CGFloat)cardRadius;
+ (CGFloat)sheetRadius;
/* shows the private palette whatever the session is, for the screen where its accent is chosen. set before
   the screen draws, put back when it leaves */
+ (BOOL)isPad;
/* interface text follows Settings > Text size a little less than pages do: rows and bars have a fixed height,
   so the scale stops at 1.3 and 0.85. a long lived view keeps its font until it asks again */
+ (CGFloat)textScale;
+ (UIFont *)systemFontOfSize:(CGFloat)size;
+ (UIFont *)boldSystemFontOfSize:(CGFloat)size;
+ (BOOL)isDark;
/* a square template icon drawn at the screen scale, cached by kind, size and color */
+ (UIImage *)icon:(YZIcon)icon size:(CGFloat)size color:(UIColor *)color;
/* a glyph of the bars and the address field: the thin outline of ios 7 in the flat design where one is drawn (back, forward, share,
   menu, close, plus, search, lock, star, bookmarks, the find arrows), the mask of the bundle elsewhere */
+ (UIImage *)chromeIcon:(YZIcon)icon size:(CGFloat)size color:(UIColor *)color;
/* the interface animations of the chrome: they finish at once when the system asks for reduced motion (ios 8 and later) */
+ (BOOL)animationsEnabled;
+ (void)animate:(void (^)(void))animations completion:(void (^)(BOOL finished))completion;
/* a picture stretched over a plain view through its layer: the corners of `caps` points keep their size and the middle
   takes the rest. a stretchable picture in a UIImageView is pretiled by UIKit into a cache of its own, and on ios 6 that
   cache kept freed keys (the zombie run named _UIImageViewPretiledImageCacheKey) and the app stopped in the next
   pool, so no picture of this kind goes into an image view */
+ (void)stretchImage:(UIImage *)image caps:(CGFloat)caps onView:(UIView *)view;
/* a view that fades in or out, hidden is set once it is gone, a scale below 1 makes it grow into place or shrink away */
@end
