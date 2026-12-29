#import <Foundation/Foundation.h>
#include "yozora_accent.h"
#include "yozora_address.h"
#include "yozora_core.h"
#include "yozora_dns.h"
#include "yozora_useragent.h"

typedef enum {
    YZLanguageRussian,
    YZLanguageEnglish,
    YZLanguageJapanese,
    YZLanguageChinese
} YZLanguage;

/* the drawing of the interface: Material cards and pills, the bars and controls the system of ios 5 to 7 draws itself, or
   the flat bars of Safari on ios 7 in the colors of the app. every system starts with the modern one */
typedef enum {
    YZDesignModern,
    YZDesignClassic,
    YZDesignFlat
} YZDesign;

/* where the bars of the modern design stand (they are always the floating ones: the address in a white pill over the page ground). bottom: one
   bar at the foot, the pill over the keys back, forward, share, menu and tabs, nothing at the top. top: no bar at the foot, one row at the top as
   Firefox has it, the pill and two keys, tabs and menu. the classic and the flat design keep their own bars */
typedef enum {
    YZBarLayoutBottom,
    YZBarLayoutTop
} YZBarLayout;

/* how the tab tray shows the tabs: a grid of cards that scroll, as Firefox does, or pages that are paged sideways one at a time, as Safari does */
typedef enum {
    YZTabsLayoutGrid,
    YZTabsLayoutPages
} YZTabsLayout;

typedef enum {
    YZThemeLight,
    YZThemeDark,
    YZThemeBlack
} YZThemeKind;

/* posted after any setting changed, the object is the YZSettings class */
extern NSString *const YZSettingsDidChangeNotification;

/* what the user chose in the settings, kept in the user defaults */
@interface YZSettings : NSObject
+ (YZLanguage)language;
/* the classic design works on ios 5 to 7 only, the flat one on ios 5 to 15, elsewhere their options are shown locked */
+ (BOOL)classicDesignAvailable;
+ (BOOL)flatDesignAvailable;
+ (YZDesign)design;
/* the blocks of the start page top to bottom, YOZORA_HOME_* values (core/yozora_home.h) boxed in NSNumber, always all three. an unset or damaged
   value is the order logo, sites, favorites */
+ (YZThemeKind)theme;
+ (BOOL)blockTrackers;
/* tiles of the page are drawn at one pixel for each point, which is faster and softer */
+ (BOOL)economyRaster;
/* the economy applies on mobile data only, on Wi-Fi pages draw as usual */
+ (BOOL)economyOnlyOnMobile;
/* what the core is given: the switch, and with economyOnlyOnMobile the network the phone is on right now */
+ (BOOL)economyRasterActive;
+ (BOOL)javascript;
/* scripts over the limit for this phone run, off by default: they are what makes a page stand still (YozoraScriptLimits.h) */
+ (BOOL)largeScripts;
+ (BOOL)blockThirdPartyCookies;
/* pages are asked for fewer animations and run them at 30 frames a second, on by default for phones under a gigabyte */
+ (BOOL)reduceMotion;
/* fonts that sites send are loaded and drawn */
+ (BOOL)webFonts;
/* the size of page text in percent */
+ (NSInteger)textZoom;
/* the range of the slider, in percent */
#define YZTextZoomMin 50
#define YZTextZoomMax 200
/* the accent chosen by the person, NO while the palette purple is kept. the private session keeps its own
   purple either way */
+ (BOOL)customAccent:(yozora_accent *)accent;
/* the accent of the private session, NO while its deep purple is kept, the private palette turns to it as the
   normal one does */
+ (BOOL)customPrivateAccent:(yozora_accent *)accent;
/* freed objects are kept and named when a message reaches one: read at launch, a change counts at the next one */
/* the designs of other systems work here too, with the bugs that come with it: a developer switch */
+ (BOOL)unlockAllDesigns;
+ (BOOL)isInterpreterBuild;
+ (BOOL)jit;
/* tiles painted by the gpu on arm64 from ios 11, on by default, applies at once */
+ (BOOL)metal;
/* not stored, the app starts in the normal profile. purples the interface, keeps pages out of the history and
   gives the core its private session. call it before the first private page is created and after the last
   profile page is parked */
+ (BOOL)incognito;
/* the user's rules for the blocker in adblock plus syntax (core/yozora_filter.h), kept in
   the profile folder. setting them gives them to the core and fills the report. NO with an
   error text when the file cannot be written */
+ (NSString *)profileDirectory;
+ (NSString *)adblockRules;
/* the server pages are resolved through, as the DNS over HTTPS address the core asks (@"" is the resolver of the system) */
+ (NSString *)dnsServer;
/* the directory of the user scripts, Library/YozoraScripts of the app. the core is given it with every applyToCore */
+ (NSString *)userscriptsDirectory;
/* the user agent the person chose, nil for the one of the port */
+ (NSString *)userAgent;
/* YES once after the user agent changed, so the interface loads the open page again with the new one */
+ (void)applyToCore;
@end
