#import <UIKit/UIKit.h>
#import "YZSettings.h"
#import "YZStrings.h"
#include "yozora_core.h"
#include "yozora_translate.h"
#include <math.h>
#include <netinet/in.h>
#include <string.h>
#import <SystemConfiguration/SystemConfiguration.h>

NSString *const YZSettingsDidChangeNotification = @"YZSettingsDidChange";

static NSString *const YZLanguageKey = @"YZLanguage";
static NSString *const YZThemeKey = @"YZTheme";
static NSString *const YZUserAgentKey = @"YZUserAgent";
static NSString *const YZBlockTrackersKey = @"YZBlockTrackers";
static NSString *const YZEconomyRasterKey = @"YZEconomyRaster";
static NSString *const YZEconomyOnlyOnMobileKey = @"YZEconomyOnlyOnMobile";
static NSString *const YZJavascriptKey = @"YZJavascript";
static NSString *const YZLargeScriptsKey = @"YZLargeScripts";
static NSString *const YZBlockThirdPartyCookiesKey = @"YZBlockThirdPartyCookies";
static NSString *const YZTextZoomKey = @"YZTextZoom";
static NSString *const YZReduceMotionKey = @"YZReduceMotion";
static NSString *const YZDesignKey = @"YZDesign";
static NSString *const YZDnsServerKey = @"YZDnsServer";
static NSString *const YZWebFontsKey = @"YZWebFonts";
static NSString *const YZTranslateNeverKey = @"YZTranslateNever";
static NSString *const YZAccentHueKey = @"YZAccentHue";
static NSString *const YZAccentSaturationKey = @"YZAccentSaturation";
static NSString *const YZAccentBrightnessKey = @"YZAccentBrightness";
static NSString *const YZPrivateAccentHueKey = @"YZPrivateAccentHue";
static NSString *const YZPrivateAccentSaturationKey = @"YZPrivateAccentSaturation";
static NSString *const YZPrivateAccentBrightnessKey = @"YZPrivateAccentBrightness";
static NSString *const YZUnlockDesignsKey = @"YZUnlockDesigns";
static NSString *const YZJitKey = @"YZJit";
static NSString *const YZMetalKey = @"YZMetal";

// colors ask for the accent on every call, so it is read once and kept until it changes. there are two
// accents, the normal profile's and the private session's, each under three keys
typedef struct {
    NSString *hueKey;
    NSString *saturationKey;
    NSString *brightnessKey;
    BOOL loaded;
    BOOL on;
    yozora_accent value;
} YZAccentSlot;

static YZAccentSlot YZNormalAccent;
static YZAccentSlot YZPrivateAccent;

// not a stored setting: a private session ends with the app
static BOOL YZIncognito = NO;

@implementation YZSettings

// a key that was never written has the default of its setting, which is not always off
+ (BOOL)boolForKey:(NSString *)key defaultValue:(BOOL)value {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    return [defaults objectForKey:key] ? [defaults boolForKey:key] : value;
}

+ (NSInteger)integerForKey:(NSString *)key defaultValue:(NSInteger)value {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    return [defaults objectForKey:key] ? [defaults integerForKey:key] : value;
}

// until a language is picked the interface follows the first language of the device when supported
static YZLanguage YZDeviceLanguage(void) {
    NSArray *preferred = [NSLocale preferredLanguages];
    NSString *first = [preferred count] ? [preferred objectAtIndex:0] : nil;
    if ([first hasPrefix:@"ru"])
        return YZLanguageRussian;
    if ([first hasPrefix:@"ja"])
        return YZLanguageJapanese;
    if ([first hasPrefix:@"zh"])
        return YZLanguageChinese;
    return YZLanguageEnglish;
}

+ (YZLanguage)language {
    NSInteger value = [self integerForKey:YZLanguageKey defaultValue:YZDeviceLanguage()];
    switch (value) {
    case YZLanguageEnglish: return YZLanguageEnglish;
    case YZLanguageJapanese: return YZLanguageJapanese;
    case YZLanguageChinese: return YZLanguageChinese;
    default: return YZLanguageRussian;
    }
}

// the classic design is the system look of ios 5 to 7 and nothing else: a later system draws bars and controls flat, so
// there the option is shown locked and a stored classic choice is ignored, unless the developer switch unlocks it. an unset choice is the modern design everywhere.
// kept in memory because every color of the interface asks for it
static NSInteger YZDesignCurrent = -1;

+ (BOOL)unlockAllDesigns { return [self boolForKey:YZUnlockDesignsKey defaultValue:NO]; }

+ (BOOL)classicDesignAvailable {
    return [[[UIDevice currentDevice] systemVersion] floatValue] < 8.0f || [self unlockAllDesigns];
}

+ (BOOL)flatDesignAvailable {
    return [[[UIDevice currentDevice] systemVersion] floatValue] < 16.0f || [self unlockAllDesigns];
}

+ (YZDesign)design {
    if (YZDesignCurrent < 0) {
        NSInteger stored = [self integerForKey:YZDesignKey defaultValue:YZDesignModern];
        if (stored == YZDesignClassic && [self classicDesignAvailable])
            YZDesignCurrent = YZDesignClassic;
        else if (stored == YZDesignFlat && [self flatDesignAvailable])
            YZDesignCurrent = YZDesignFlat;
        else
            YZDesignCurrent = YZDesignModern;
    }
    return (YZDesign)YZDesignCurrent;
}

+ (YZThemeKind)theme {
    NSInteger value = [self integerForKey:YZThemeKey defaultValue:YZThemeLight];
    return value == YZThemeDark ? YZThemeDark : (value == YZThemeBlack ? YZThemeBlack : YZThemeLight);
}

// blocking is on until the user turns it off, a missing key is not an off switch
+ (BOOL)blockTrackers { return [self boolForKey:YZBlockTrackersKey defaultValue:YES]; }

+ (BOOL)economyRaster { return [self boolForKey:YZEconomyRasterKey defaultValue:NO]; }
+ (BOOL)economyOnlyOnMobile { return [self boolForKey:YZEconomyOnlyOnMobileKey defaultValue:NO]; }

// whether the phone reaches the network over the cell radio. the flags come from the system and change when the person leaves a Wi-Fi network,
// so the economy follows the connection without a restart. a phone with no route counts as not mobile: nothing loads, nothing to save
static BOOL YZOnMobileData;
static SCNetworkReachabilityRef YZReachability;

static void YZReachabilityChanged(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags, void *info) {
    (void)target;
    (void)info;
    BOOL mobile = (flags & kSCNetworkReachabilityFlagsReachable) && (flags & kSCNetworkReachabilityFlagsIsWWAN);
    if (mobile == YZOnMobileData)
        return;
    YZOnMobileData = mobile;
    if ([YZSettings economyOnlyOnMobile])
        [YZSettings applyToCore];
}

// one watcher for the life of the process: the connection is a property of the phone, not of a tab
static void YZStartWatchingNetwork(void) {
    if (YZReachability)
        return;
    struct sockaddr_in any;
    memset(&any, 0, sizeof any);
    any.sin_len = sizeof any;
    any.sin_family = AF_INET;
    YZReachability = SCNetworkReachabilityCreateWithAddress(kCFAllocatorDefault, (const struct sockaddr *)&any);
    if (!YZReachability) {
        NSLog(@"yozora: the network watcher could not be made, the economy on mobile data only stays off");
        return;
    }
    SCNetworkReachabilityFlags flags = 0;
    if (SCNetworkReachabilityGetFlags(YZReachability, &flags))
        YZOnMobileData = (flags & kSCNetworkReachabilityFlagsReachable) && (flags & kSCNetworkReachabilityFlagsIsWWAN);
    if (!SCNetworkReachabilitySetCallback(YZReachability, YZReachabilityChanged, NULL)
        || !SCNetworkReachabilityScheduleWithRunLoop(YZReachability, CFRunLoopGetMain(), kCFRunLoopCommonModes))
        NSLog(@"yozora: the network watcher could not start, the connection is read once");
}

+ (BOOL)economyRasterActive {
    if (![self economyRaster])
        return NO;
    return ![self economyOnlyOnMobile] || YZOnMobileData;
}

+ (BOOL)javascript { return [self boolForKey:YZJavascriptKey defaultValue:YES]; }

+ (BOOL)largeScripts { return [self boolForKey:YZLargeScriptsKey defaultValue:NO]; }

+ (BOOL)blockThirdPartyCookies { return [self boolForKey:YZBlockThirdPartyCookiesKey defaultValue:NO]; }

// fewer animations on the phones of ios 6, full ones on others until the person asks for fewer. the setting makes WebCore think the phone is in low power
// mode (animation frames at 30 a second) and sends the reduced motion preference to every site
+ (BOOL)reduceMotion {
    return [self boolForKey:YZReduceMotionKey defaultValue:[[NSProcessInfo processInfo] physicalMemory] < 1700ULL * 1024 * 1024];
}

// the bottom bar always leaves on a long scroll down, this adds the address bar to it. off until asked for: a
// page that grows under the finger is not what every person wants

+ (BOOL)webFonts { return [self boolForKey:YZWebFontsKey defaultValue:YES]; }

+ (NSInteger)textZoom {
    NSInteger value = [self integerForKey:YZTextZoomKey defaultValue:100];
    // a value stored by an older build is one of its steps, all inside the range of the slider
    return value >= YZTextZoomMin && value <= YZTextZoomMax ? value : 100;
}

// a list of codes under one key: the base of a code is the language ("fr-CA" is "fr")
+ (NSString *)translateBase:(NSString *)code {
    int index = yozora_tr_language_find([code UTF8String]);
    return index < 0 ? nil : [NSString stringWithUTF8String:yozora_tr_language_code((size_t)index)];
}
// german is read without a translation until the person says otherwise: the phone is often set to english and every german page
// would come with the offer over a third of its small screen
+ (NSArray *)translateList:(NSString *)key {
    NSArray *stored = [[NSUserDefaults standardUserDefaults] arrayForKey:key];
    return stored || ![key isEqualToString:YZTranslateNeverKey] ? stored : [NSArray arrayWithObject:@"de"];
}
+ (BOOL)translateList:(NSString *)key contains:(NSString *)code {
    NSString *base = [self translateBase:code];
    return base && [[self translateList:key] containsObject:base];
}
+ (void)translateList:(NSString *)key set:(BOOL)on code:(NSString *)code {
    NSString *base = [self translateBase:code];
    if (!base)
        return;
    NSMutableArray *list = [NSMutableArray arrayWithArray:[self translateList:key]];
    if (on && ![list containsObject:base])
        [list addObject:base];
    else if (!on)
        [list removeObject:base];
    [[NSUserDefaults standardUserDefaults] setObject:list forKey:key];
    [[NSUserDefaults standardUserDefaults] synchronize];
    [[NSNotificationCenter defaultCenter] postNotificationName:YZSettingsDidChangeNotification object:self];
}

static YZAccentSlot *YZSlot(BOOL isPrivate) {
    YZAccentSlot *slot = isPrivate ? &YZPrivateAccent : &YZNormalAccent;
    if (!slot->hueKey) {
        slot->hueKey = isPrivate ? YZPrivateAccentHueKey : YZAccentHueKey;
        slot->saturationKey = isPrivate ? YZPrivateAccentSaturationKey : YZAccentSaturationKey;
        slot->brightnessKey = isPrivate ? YZPrivateAccentBrightnessKey : YZAccentBrightnessKey;
    }
    return slot;
}

static BOOL YZReadAccent(BOOL isPrivate, yozora_accent *accent) {
    YZAccentSlot *slot = YZSlot(isPrivate);
    if (!slot->loaded) {
        NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
        // all three keys are written together, a partial set is not an accent
        slot->on = [defaults objectForKey:slot->hueKey] && [defaults objectForKey:slot->saturationKey] && [defaults objectForKey:slot->brightnessKey];
        if (slot->on) {
            slot->value.hue = fminf(360, fmaxf(0, [defaults floatForKey:slot->hueKey]));
            slot->value.saturation = fminf(1, fmaxf(0, [defaults floatForKey:slot->saturationKey]));
            slot->value.brightness = fminf(1, fmaxf(0, [defaults floatForKey:slot->brightnessKey]));
        }
        slot->loaded = YES;
    }
    if (slot->on && accent)
        *accent = slot->value;
    return slot->on;
}

+ (BOOL)customAccent:(yozora_accent *)accent { return YZReadAccent(NO, accent); }
+ (BOOL)customPrivateAccent:(yozora_accent *)accent { return YZReadAccent(YES, accent); }

// the armv7 jit ran pages on a phone. the arm64 one has not run on a device and ios 15 and later may refuse or
// kill the executable mapping while javascriptcore starts, before the crash recorder of a launch could say so,
// so a new install runs arm64 in the interpreter until the switch in developer settings is turned on
+ (BOOL)isInterpreterBuild {
    return [[[NSBundle mainBundle] objectForInfoDictionaryKey:@"YZInterpreterBuild"] boolValue];
}

+ (BOOL)jit {
    if ([self isInterpreterBuild])
        return NO;
#if defined(__arm64__)
    return [self boolForKey:YZJitKey defaultValue:NO];
#else
    return [self boolForKey:YZJitKey defaultValue:YES];
#endif
}

+ (BOOL)metal { return [self boolForKey:YZMetalKey defaultValue:NO]; }

+ (BOOL)incognito { return YZIncognito; }

static const NSUInteger YZAdblockRulesLimit = 256 * 1024;

static NSString *YZAdblockRulesPath(void) {
    return [[YZSettings profileDirectory] stringByAppendingPathComponent:@"adblock-rules.txt"];
}

+ (NSString *)adblockRules {
    NSData *data = [NSData dataWithContentsOfFile:YZAdblockRulesPath()];
    if (![data length] || [data length] > YZAdblockRulesLimit)
        return @"";
    NSString *text = [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
    return text ? text : @"";
}

// a stored address is read through the core again, an edited preferences file cannot hand the loader anything the settings would refuse
+ (NSString *)dnsServer {
    NSString *stored = [[NSUserDefaults standardUserDefaults] stringForKey:YZDnsServerKey];
    char url[YOZORA_DNS_CAPACITY];
    if (![stored length] || yozora_dns_normalize([stored UTF8String], url, sizeof url) != YOZORA_DNS_OK)
        return @"";
    return [NSString stringWithUTF8String:url];
}

+ (NSString *)profileDirectory {
    static NSString *directory;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        directory = [[NSHomeDirectory() stringByAppendingPathComponent:@"Library/WebKit6"] copy];
        NSDictionary *mode = [NSDictionary dictionaryWithObject:[NSNumber numberWithUnsignedShort:0700] forKey:NSFilePosixPermissions];
        [[NSFileManager defaultManager] createDirectoryAtPath:directory withIntermediateDirectories:YES attributes:mode error:NULL];
    });
    return directory;
}

+ (NSString *)userscriptsDirectory {
    NSArray *roots = NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, YES);
    NSString *library = [roots count] ? [roots objectAtIndex:0] : [NSHomeDirectory() stringByAppendingPathComponent:@"Library"];
    return [library stringByAppendingPathComponent:@"WebKit6Scripts"];
}

+ (NSString *)userAgent {
    NSString *stored = [[NSUserDefaults standardUserDefaults] stringForKey:YZUserAgentKey];
    return [stored length] ? stored : nil;
}

+ (void)applyToCore {
    static BOOL rulesGiven;
    if (!rulesGiven) {
        rulesGiven = YES;
        NSData *rules = [[self adblockRules] dataUsingEncoding:NSUTF8StringEncoding];
        yozora_adblock_set_rules([rules bytes], [rules length], NULL);
    }
    yozora_options options;
    options.javascript = [self javascript] ? 1 : 0;
    options.text_zoom_percent = (int)[self textZoom];
    options.block_third_party_cookies = [self blockThirdPartyCookies] ? 1 : 0;
    options.reduce_motion = [self reduceMotion] ? 1 : 0;
    options.web_fonts = [self webFonts] ? 1 : 0;
    // no WebGL: the engine is built without it, a page of 3D models is nothing for these phones
#ifdef __LP64__
    options.webgl = 1;
#else
    options.webgl = 0;
#endif
    // links to other apps are always offered, there is no setting for it
    options.external_links = 1;
    // sites follow the dark themes of the browser when they have a dark design
    options.dark_appearance = ([self theme] != YZThemeLight || YZIncognito) ? 1 : 0;
    yozora_set_options(&options);
    yozora_set_large_scripts([self largeScripts] ? 1 : 0);
    yozora_set_tracker_blocking([self blockTrackers] ? 1 : 0);
    YZStartWatchingNetwork();
    yozora_set_economy_raster([self economyRasterActive] ? 1 : 0);
    yozora_dns_set([[self dnsServer] UTF8String]);
    yozora_userscripts_set_directory([[self userscriptsDirectory] fileSystemRepresentation]);
    // a stored text the core refuses (the defaults file was edited by hand) must not leave an older choice in force
    if (yozora_set_user_agent([[self userAgent] UTF8String]) != 0) {
        NSLog(@"yozora: the stored user agent was refused by the core, the one of the port is used");
        yozora_set_user_agent(NULL);
    }
}

@end
