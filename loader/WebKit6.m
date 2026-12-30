// the small part Substrate loads into every app: decides whether the engine is used there and then loads it. the apps themselves stay as they are
#import <UIKit/UIKit.h>
#import <objc/message.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SETTINGS @"/private/var/mobile/Library/Preferences/com.aronsz26.webkit6.safari.plist"
#define ENGINE "/private/var/lib/webkit6/WebKit6Safari.dylib"

static BOOL Safari;
static NSString *Folder, *Guard;

static BOOL Loaded;
static NSString *Fault;
// since when safari is on the screen, 0 while it is not. still there at the next start it was ended: by a crash, or by ios without a word
static double Open;
static NSMutableArray *Ended;

// how the last start went is kept too, for the page with the diagnostics
static BOOL WriteGuard(int starts) {
    NSMutableDictionary *state = [NSMutableDictionary dictionaryWithObject:[NSNumber numberWithInt:starts] forKey:@"starts"];
    if (Loaded)
        [state setObject:[NSNumber numberWithBool:YES] forKey:@"loaded"];
    if (Fault)
        [state setObject:Fault forKey:@"fault"];
    if (Open)
        [state setObject:[NSNumber numberWithDouble:Open] forKey:@"open"];
    if ([Ended count])
        [state setObject:Ended forKey:@"ended"];
    if ([state writeToFile:Guard atomically:YES])
        return YES;
    NSLog(@"webkit6: could not save startup state");
    return NO;
}

@interface WK6Guard : NSObject
@end
@implementation WK6Guard
+ (void)fine { WriteGuard(0); }
+ (void)left:(NSNotification *)notification {
    Open = 0;
    WriteGuard(0);
}
+ (void)back:(NSNotification *)notification {
    Open = Safari ? [[NSDate date] timeIntervalSince1970] : 0;
    WriteGuard(0);
}
+ (void)tellOff:(NSNotification *)notification {
    NSArray *languages = [NSLocale preferredLanguages];
    BOOL german = [languages count] && [[languages objectAtIndex:0] hasPrefix:@"de"];
    NSString *name = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleDisplayName"];
    if (Safari || ![name length])
        name = Safari ? @"Safari" : [[NSProcessInfo processInfo] processName];
    NSString *text = german ? @"%@ ist mehrmals gleich nach dem Start abgestürzt. WebKit6 ist hier deshalb aus. Einstellungen → WebKit6 schaltet es wieder ein."
                            : @"%@ crashed several times right after its start, so WebKit6 is off here. Settings → WebKit6 turns it on again.";
    UIAlertView *alert = [[UIAlertView alloc] initWithTitle:@"WebKit6" message:[NSString stringWithFormat:text, name]
        delegate:nil cancelButtonTitle:@"OK" otherButtonTitles:nil];
    [alert show];
    [alert release];
}
@end

static time_t Changed(NSString *path) {
    struct stat info;
    return stat([path fileSystemRepresentation], &info) ? 0 : info.st_mtime;
}

// the login of a hotspot and the pages of the home screen are on as safari is, every other app has a switch
static BOOL Wanted(NSString *app, NSDictionary *settings) {
    // the pages of cydia call into the app through the web view of the system. without them nobody gets rid of a tweak
    if ([app isEqualToString:@"com.saurik.Cydia"])
        return NO;
    id value = Safari ? [settings objectForKey:@"Enabled"] : [settings objectForKey:[@"App-" stringByAppendingString:app]];
    if (value)
        return [value isKindOfClass:[NSNumber class]] && [value boolValue];
    if (Safari || [app isEqualToString:@"com.apple.WebSheet"] || [app isEqualToString:@"com.apple.webapp"])
        return YES;
    // the switch for all takes the apps nobody decided about. those of apple show their pages past UIWebView
    id all = [settings objectForKey:@"AllApps"];
    return [all isKindOfClass:[NSNumber class]] && [all boolValue] && ![app hasPrefix:@"com.apple."];
}

static void Load(void) {
    static BOOL done;
    if (done)
        return;
    done = YES;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    NSDictionary *last = [NSDictionary dictionaryWithContentsOfFile:Guard];
    id count = [last objectForKey:@"starts"];
    int starts = [count isKindOfClass:[NSNumber class]] ? MAX(0, [count intValue]) : 0;
    if (Safari) {
        NSArray *ended = [last objectForKey:@"ended"];
        Ended = [ended isKindOfClass:[NSArray class]] ? [ended mutableCopy] : [[NSMutableArray alloc] init];
        double now = [[NSDate date] timeIntervalSince1970];
        if ([[last objectForKey:@"open"] isKindOfClass:[NSNumber class]])
            [Ended addObject:[NSArray arrayWithObjects:[last objectForKey:@"open"], [NSNumber numberWithDouble:now], nil]];
        while ([Ended count] > 30)
            [Ended removeObjectAtIndex:0];
        Open = now;
    }
    // a switch moved after the last start is a new try
    if (starts && Changed(SETTINGS) > Changed(Guard))
        starts = 0;
    if (starts >= 3) {
        if ([[UIApplication sharedApplication] keyWindow])
            [WK6Guard performSelector:@selector(tellOff:) withObject:nil afterDelay:0];
        else
            [center addObserver:[WK6Guard class] selector:@selector(tellOff:) name:UIApplicationDidFinishLaunchingNotification object:nil];
        [pool drain];
        return;
    }
    if (!Safari && ![[NSFileManager defaultManager] createDirectoryAtPath:Folder withIntermediateDirectories:YES attributes:nil error:NULL]) {
        NSLog(@"webkit6: could not create the app data folder");
        [pool drain];
        return;
    }
    // counted before anything can go wrong, forgotten when the app ran for a while or was left
    if (!WriteGuard(starts + 1)) {
        // nothing would stop a crash that comes back at every start
        NSLog(@"webkit6: %@ cannot be written, the engine stays off", Guard);
        [pool drain];
        return;
    }
    // an existing file asks for the messages of the engine, for looking into a fault
    int log = open([[Folder stringByAppendingPathComponent:@"log.txt"] fileSystemRepresentation], O_WRONLY | O_NOFOLLOW | O_NONBLOCK);
    BOOL tracing = NO;
    if (log >= 0) {
        struct stat info;
        if (!fstat(log, &info) && S_ISREG(info.st_mode) && info.st_nlink == 1 && !ftruncate(log, 0))
            tracing = dup2(log, STDERR_FILENO) >= 0;
        if (log != STDERR_FILENO || !tracing)
            close(log);
    }
    CFAbsoluteTime began = CFAbsoluteTimeGetCurrent();
    void *engine = dlopen(ENGINE, RTLD_NOW | RTLD_LOCAL);
    const char *entry = Safari ? "webkit6_safari_start" : "webkit6_apps_start";
    void *start = engine ? dlsym(engine, entry) : NULL;
    if (!start) {
        const char *text = dlerror();
        Fault = [[NSString alloc] initWithUTF8String:text ? text : "missing engine entry point"];
        NSLog(@"webkit6: %@", Fault);
        if (engine)
            dlclose(engine);
        Open = 0;
        WriteGuard(starts);
        [pool drain];
        return;
    }
    if (Safari)
        ((void (*)(void))start)();
    else
        ((void (*)(const char *))start)([Folder fileSystemRepresentation]);
    Loaded = YES;
    if (tracing)
        NSLog(@"webkit6: the engine came up in %d ms", (int)((CFAbsoluteTimeGetCurrent() - began) * 1000));
    [center addObserver:[WK6Guard class] selector:@selector(left:) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [center addObserver:[WK6Guard class] selector:@selector(back:) name:UIApplicationWillEnterForegroundNotification object:nil];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 25 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ [WK6Guard fine]; });
    [pool drain];
}

// most apps never show a page. the engine comes with their first web view, before the one of the system takes its memory
static id (*old_alloc)(id, SEL);
static id new_alloc(id self, SEL _cmd) {
    if ([NSThread isMainThread])
        Load();
    return old_alloc(self, _cmd);
}
static id (*old_allocWithZone)(id, SEL, NSZone *);
static id new_allocWithZone(id self, SEL _cmd, NSZone *zone) {
    if ([NSThread isMainThread])
        Load();
    return old_allocWithZone(self, _cmd, zone);
}
static IMP Take(Class type, SEL message, IMP replacement) {
    Method method = type ? class_getInstanceMethod(type, message) : NULL;
    if (!method) {
        NSLog(@"webkit6: missing %@", NSStringFromSelector(message));
        return NULL;
    }
    IMP old = method_getImplementation(method);
    if (!class_addMethod(type, message, replacement, method_getTypeEncoding(method)))
        method_setImplementation(method, replacement);
    return old;
}

// Settings > Safari > Clear Cookies and Data knows nothing of this engine. a file tells safari to clear its own the next time it is seen
static void (*old_deleteAllData)(id, SEL, id);
static void new_deleteAllData(id self, SEL _cmd, id sender) {
    int asked = open("/private/var/lib/webkit6/data/clear", O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (asked >= 0)
        close(asked);
    else
        NSLog(@"webkit6: could not request clearing Safari data");
    old_deleteAllData(self, _cmd, sender);
}

@interface WK6Settings : NSObject
@end
@implementation WK6Settings
+ (void)loaded:(NSNotification *)note {
    (void)note;
    Class type = objc_getClass("SafariSettingsController");
    if (!old_deleteAllData && type && class_getInstanceMethod(type, @selector(deleteAllData:)))
        *(IMP *)&old_deleteAllData = Take(type, @selector(deleteAllData:), (IMP)new_deleteAllData);
}
@end

__attribute__((constructor)) static void Start(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSBundle *bundle = [NSBundle mainBundle];
    NSString *app = [bundle bundleIdentifier];
    Safari = !strcmp(getprogname(), "MobileSafari");
    // the page of safari in there is a bundle that comes when somebody opens it
    if ([app isEqualToString:@"com.apple.Preferences"]) {
        [[NSNotificationCenter defaultCenter] addObserver:[WK6Settings class] selector:@selector(loaded:) name:NSBundleDidLoadNotification object:nil];
        [WK6Settings loaded:nil];
    }
    // the service for the bookmarks carries the same identifier as safari and shows no pages
    if (![app length] || ![[bundle bundlePath] hasSuffix:@".app"] || [app isEqualToString:@"com.apple.springboard"] || (!Safari && [app isEqualToString:@"com.apple.mobilesafari"])
        || !Wanted(app, [NSDictionary dictionaryWithContentsOfFile:SETTINGS])) {
        [pool drain];
        return;
    }
    if (Safari) {
        Folder = @"/private/var/lib/webkit6/data";
        Guard = @"/private/var/mobile/Library/Preferences/com.aronsz26.webkit6.safari.guard.plist";
    } else {
        // an app of the store keeps it in its own container. those of the system have none, and this is the one place all of their sandboxes let them write
        NSString *home = NSHomeDirectory();
        BOOL shared = [home hasSuffix:@"/var/mobile"] || [home hasSuffix:@"/var/root"];
        Folder = [[home stringByAppendingPathComponent:shared ? [@"Library/WebKit/WebKit6/Apps/" stringByAppendingString:app] : @"Library/WebKit6"] retain];
        Guard = [[Folder stringByAppendingPathComponent:@"guard.plist"] retain];
    }
    // these are nothing but pages, or reach them past the calls of UIWebView
    if (Safari || [app isEqualToString:@"com.apple.WebSheet"] || [app isEqualToString:@"com.apple.webapp"] || [app isEqualToString:@"com.google.GoogleMobile"])
        Load();
    else {
        Class type = object_getClass((id)objc_getClass("UIWebView"));
        *(IMP *)&old_alloc = Take(type, @selector(alloc), (IMP)new_alloc);
        *(IMP *)&old_allocWithZone = Take(type, @selector(allocWithZone:), (IMP)new_allocWithZone);
    }
    [pool drain];
}
