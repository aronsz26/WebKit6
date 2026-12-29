#import <UIKit/UIKit.h>
#import "W6Settings.h"
#import "W6Strings.h"
#include "websix_core.h"
#include "websix_translate.h"
#include <math.h>
#include <netinet/in.h>
#include <string.h>
#import <SystemConfiguration/SystemConfiguration.h>

NSString *const W6SettingsDidChangeNotification = @"W6SettingsDidChange";

static NSString *const W6LanguageKey = @"W6Language";
static NSString *const W6ThemeKey = @"W6Theme";
static NSString *const W6UserAgentKey = @"W6UserAgent";
static NSString *const W6BlockTrackersKey = @"W6BlockTrackers";
static NSString *const W6EconomyRasterKey = @"W6EconomyRaster";
static NSString *const W6EconomyOnlyOnMobileKey = @"W6EconomyOnlyOnMobile";
static NSString *const W6JavascriptKey = @"W6Javascript";
static NSString *const W6LargeScriptsKey = @"W6LargeScripts";
static NSString *const W6BlockThirdPartyCookiesKey = @"W6BlockThirdPartyCookies";
static NSString *const W6TextZoomKey = @"W6TextZoom";
static NSString *const W6ReduceMotionKey = @"W6ReduceMotion";
static NSString *const W6DesignKey = @"W6Design";
static NSString *const W6DnsServerKey = @"W6DnsServer";
static NSString *const W6WebFontsKey = @"W6WebFonts";
static NSString *const W6TranslateNeverKey = @"W6TranslateNever";
static NSString *const W6AccentHueKey = @"W6AccentHue";
static NSString *const W6AccentSaturationKey = @"W6AccentSaturation";
static NSString *const W6AccentBrightnessKey = @"W6AccentBrightness";
static NSString *const W6PrivateAccentHueKey = @"W6PrivateAccentHue";
static NSString *const W6PrivateAccentSaturationKey = @"W6PrivateAccentSaturation";
static NSString *const W6PrivateAccentBrightnessKey = @"W6PrivateAccentBrightness";
static NSString *const W6UnlockDesignsKey = @"W6UnlockDesigns";
static NSString *const W6JitKey = @"W6Jit";
static NSString *const W6MetalKey = @"W6Metal";

// colors ask for the accent on every call, so it is read once and kept until it changes. there are two
// accents, the normal profile's and the private session's, each under three keys
typedef struct {
    NSString *hueKey;
    NSString *saturationKey;
    NSString *brightnessKey;
    BOOL loaded;
    BOOL on;
    websix_accent value;
} W6AccentSlot;

static W6AccentSlot W6NormalAccent;
static W6AccentSlot W6PrivateAccent;

// not a stored setting: a private session ends with the app
static BOOL W6Incognito = NO;

@implementation W6Settings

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
static W6Language W6DeviceLanguage(void) {
    NSArray *preferred = [NSLocale preferredLanguages];
    NSString *first = [preferred count] ? [preferred objectAtIndex:0] : nil;
    if ([first hasPrefix:@"ru"])
        return W6LanguageRussian;
    if ([first hasPrefix:@"ja"])
        return W6LanguageJapanese;
    if ([first hasPrefix:@"zh"])
        return W6LanguageChinese;
    return W6LanguageEnglish;
}

+ (W6Language)language {
    NSInteger value = [self integerForKey:W6LanguageKey defaultValue:W6DeviceLanguage()];
    switch (value) {
    case W6LanguageEnglish: return W6LanguageEnglish;
    case W6LanguageJapanese: return W6LanguageJapanese;
    case W6LanguageChinese: return W6LanguageChinese;
    default: return W6LanguageRussian;
    }
}

// the classic design is the system look of ios 5 to 7 and nothing else: a later system draws bars and controls flat, so
// there the option is shown locked and a stored classic choice is ignored, unless the developer switch unlocks it. an unset choice is the modern design everywhere.
// kept in memory because every color of the interface asks for it
static NSInteger W6DesignCurrent = -1;

+ (BOOL)unlockAllDesigns { return [self boolForKey:W6UnlockDesignsKey defaultValue:NO]; }

+ (BOOL)classicDesignAvailable {
    return [[[UIDevice currentDevice] systemVersion] floatValue] < 8.0f || [self unlockAllDesigns];
}

+ (BOOL)flatDesignAvailable {
    return [[[UIDevice currentDevice] systemVersion] floatValue] < 16.0f || [self unlockAllDesigns];
}

+ (W6Design)design {
    if (W6DesignCurrent < 0) {
        NSInteger stored = [self integerForKey:W6DesignKey defaultValue:W6DesignModern];
        if (stored == W6DesignClassic && [self classicDesignAvailable])
            W6DesignCurrent = W6DesignClassic;
        else if (stored == W6DesignFlat && [self flatDesignAvailable])
            W6DesignCurrent = W6DesignFlat;
        else
            W6DesignCurrent = W6DesignModern;
    }
    return (W6Design)W6DesignCurrent;
}

+ (W6ThemeKind)theme {
    NSInteger value = [self integerForKey:W6ThemeKey defaultValue:W6ThemeLight];
    return value == W6ThemeDark ? W6ThemeDark : (value == W6ThemeBlack ? W6ThemeBlack : W6ThemeLight);
}

// blocking is on until the user turns it off, a missing key is not an off switch
+ (BOOL)blockTrackers { return [self boolForKey:W6BlockTrackersKey defaultValue:YES]; }

+ (BOOL)economyRaster { return [self boolForKey:W6EconomyRasterKey defaultValue:NO]; }
+ (BOOL)economyOnlyOnMobile { return [self boolForKey:W6EconomyOnlyOnMobileKey defaultValue:NO]; }

// whether the phone reaches the network over the cell radio. the flags come from the system and change when the person leaves a Wi-Fi network,
// so the economy follows the connection without a restart. a phone with no route counts as not mobile: nothing loads, nothing to save
static BOOL W6OnMobileData;
static SCNetworkReachabilityRef W6Reachability;

static void W6ReachabilityChanged(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags, void *info) {
    (void)target;
    (void)info;
    BOOL mobile = (flags & kSCNetworkReachabilityFlagsReachable) && (flags & kSCNetworkReachabilityFlagsIsWWAN);
    if (mobile == W6OnMobileData)
        return;
    W6OnMobileData = mobile;
    if ([W6Settings economyOnlyOnMobile])
        [W6Settings applyToCore];
}

// one watcher for the life of the process: the connection is a property of the phone, not of a tab
static void W6StartWatchingNetwork(void) {
    if (W6Reachability)
        return;
    struct sockaddr_in any;
    memset(&any, 0, sizeof any);
    any.sin_len = sizeof any;
    any.sin_family = AF_INET;
    W6Reachability = SCNetworkReachabilityCreateWithAddress(kCFAllocatorDefault, (const struct sockaddr *)&any);
    if (!W6Reachability) {
        NSLog(@"webkit6: the network watcher could not be made, the economy on mobile data only stays off");
        return;
    }
    SCNetworkReachabilityFlags flags = 0;
    if (SCNetworkReachabilityGetFlags(W6Reachability, &flags))
        W6OnMobileData = (flags & kSCNetworkReachabilityFlagsReachable) && (flags & kSCNetworkReachabilityFlagsIsWWAN);
    if (!SCNetworkReachabilitySetCallback(W6Reachability, W6ReachabilityChanged, NULL)
        || !SCNetworkReachabilityScheduleWithRunLoop(W6Reachability, CFRunLoopGetMain(), kCFRunLoopCommonModes))
        NSLog(@"webkit6: the network watcher could not start, the connection is read once");
}

+ (BOOL)economyRasterActive {
    if (![self economyRaster])
        return NO;
    return ![self economyOnlyOnMobile] || W6OnMobileData;
}

+ (BOOL)javascript { return [self boolForKey:W6JavascriptKey defaultValue:YES]; }

+ (BOOL)largeScripts { return [self boolForKey:W6LargeScriptsKey defaultValue:NO]; }

+ (BOOL)blockThirdPartyCookies { return [self boolForKey:W6BlockThirdPartyCookiesKey defaultValue:NO]; }

// fewer animations on the phones of ios 6, full ones on others until the person asks for fewer. the setting makes WebCore think the phone is in low power
// mode (animation frames at 30 a second) and sends the reduced motion preference to every site
+ (BOOL)reduceMotion {
    return [self boolForKey:W6ReduceMotionKey defaultValue:[[NSProcessInfo processInfo] physicalMemory] < 1700ULL * 1024 * 1024];
}

// the bottom bar always leaves on a long scroll down, this adds the address bar to it. off until asked for: a
// page that grows under the finger is not what every person wants

+ (BOOL)webFonts { return [self boolForKey:W6WebFontsKey defaultValue:YES]; }

+ (NSInteger)textZoom {
    NSInteger value = [self integerForKey:W6TextZoomKey defaultValue:100];
    // a value stored by an older build is one of its steps, all inside the range of the slider
    return value >= W6TextZoomMin && value <= W6TextZoomMax ? value : 100;
}

// a list of codes under one key: the base of a code is the language ("fr-CA" is "fr")
+ (NSString *)translateBase:(NSString *)code {
    int index = websix_tr_language_find([code UTF8String]);
    return index < 0 ? nil : [NSString stringWithUTF8String:websix_tr_language_code((size_t)index)];
}
// german is read without a translation until the person says otherwise: the phone is often set to english and every german page
// would come with the offer over a third of its small screen
+ (NSArray *)translateList:(NSString *)key {
    NSArray *stored = [[NSUserDefaults standardUserDefaults] arrayForKey:key];
    return stored || ![key isEqualToString:W6TranslateNeverKey] ? stored : [NSArray arrayWithObject:@"de"];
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
    [[NSNotificationCenter defaultCenter] postNotificationName:W6SettingsDidChangeNotification object:self];
}

static W6AccentSlot *W6Slot(BOOL isPrivate) {
    W6AccentSlot *slot = isPrivate ? &W6PrivateAccent : &W6NormalAccent;
    if (!slot->hueKey) {
        slot->hueKey = isPrivate ? W6PrivateAccentHueKey : W6AccentHueKey;
        slot->saturationKey = isPrivate ? W6PrivateAccentSaturationKey : W6AccentSaturationKey;
        slot->brightnessKey = isPrivate ? W6PrivateAccentBrightnessKey : W6AccentBrightnessKey;
    }
    return slot;
}

static BOOL W6ReadAccent(BOOL isPrivate, websix_accent *accent) {
    W6AccentSlot *slot = W6Slot(isPrivate);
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

+ (BOOL)customAccent:(websix_accent *)accent { return W6ReadAccent(NO, accent); }
+ (BOOL)customPrivateAccent:(websix_accent *)accent { return W6ReadAccent(YES, accent); }

// the armv7 jit ran pages on a phone. the arm64 one has not run on a device and ios 15 and later may refuse or
// kill the executable mapping while javascriptcore starts, before the crash recorder of a launch could say so,
// so a new install runs arm64 in the interpreter until the switch in developer settings is turned on
+ (BOOL)isInterpreterBuild {
    return [[[NSBundle mainBundle] objectForInfoDictionaryKey:@"W6InterpreterBuild"] boolValue];
}

+ (BOOL)jit {
    if ([self isInterpreterBuild])
        return NO;
#if defined(__arm64__)
    return [self boolForKey:W6JitKey defaultValue:NO];
#else
    return [self boolForKey:W6JitKey defaultValue:YES];
#endif
}

+ (BOOL)metal { return [self boolForKey:W6MetalKey defaultValue:NO]; }

+ (BOOL)incognito { return W6Incognito; }

static const NSUInteger W6AdblockRulesLimit = 256 * 1024;

static NSString *W6AdblockRulesPath(void) {
    return [[W6Settings profileDirectory] stringByAppendingPathComponent:@"adblock-rules.txt"];
}

+ (NSString *)adblockRules {
    NSData *data = [NSData dataWithContentsOfFile:W6AdblockRulesPath()];
    if (![data length] || [data length] > W6AdblockRulesLimit)
        return @"";
    NSString *text = [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
    return text ? text : @"";
}

// a stored address is read through the core again, an edited preferences file cannot hand the loader anything the settings would refuse
+ (NSString *)dnsServer {
    NSString *stored = [[NSUserDefaults standardUserDefaults] stringForKey:W6DnsServerKey];
    char url[WEBSIX_DNS_CAPACITY];
    if (![stored length] || websix_dns_normalize([stored UTF8String], url, sizeof url) != WEBSIX_DNS_OK)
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
    NSString *stored = [[NSUserDefaults standardUserDefaults] stringForKey:W6UserAgentKey];
    return [stored length] ? stored : nil;
}

+ (void)applyToCore {
    static BOOL rulesGiven;
    if (!rulesGiven) {
        rulesGiven = YES;
        NSData *rules = [[self adblockRules] dataUsingEncoding:NSUTF8StringEncoding];
        websix_adblock_set_rules([rules bytes], [rules length], NULL);
    }
    websix_options options;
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
    options.dark_appearance = ([self theme] != W6ThemeLight || W6Incognito) ? 1 : 0;
    websix_set_options(&options);
    websix_set_large_scripts([self largeScripts] ? 1 : 0);
    websix_set_tracker_blocking([self blockTrackers] ? 1 : 0);
    W6StartWatchingNetwork();
    websix_set_economy_raster([self economyRasterActive] ? 1 : 0);
    websix_dns_set([[self dnsServer] UTF8String]);
    websix_userscripts_set_directory([[self userscriptsDirectory] fileSystemRepresentation]);
    // a stored text the core refuses (the defaults file was edited by hand) must not leave an older choice in force
    if (websix_set_user_agent([[self userAgent] UTF8String]) != 0) {
        NSLog(@"webkit6: the stored user agent was refused by the core, the one of the port is used");
        websix_set_user_agent(NULL);
    }
}

@end
