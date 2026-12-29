// what the files of the app find in place of the bundle and the settings of an app
#import "W6Safari.h"
#import "../app/W6Settings.h"
#undef mainBundle
#undef standardUserDefaults

#define W6MainSettings @"/private/var/mobile/Library/Preferences/com.aronsz26.webkit6.safari.plist"
static NSString *W6Folder;

void W6UseFolder(NSString *folder) {
    [W6Folder autorelease];
    W6Folder = [folder copy];
}
NSString *W6DataFolder(void) { return W6Folder ? W6Folder : @"/private/var/lib/webkit6/data"; }
NSString *W6SettingsFile(void) { return W6Folder ? [W6Folder stringByAppendingPathComponent:@"settings.plist"] : W6MainSettings; }
const char *W6RelaySocket(void) { return W6Folder ? NULL : "/private/var/lib/webkit6/data/stream"; }

@interface W6SafariDefaults : NSObject {
    NSMutableDictionary *_values;
}
- (void)reload;
@end

@implementation W6SafariDefaults
- (id)init {
    self = [super init];
    if (self)
        [self reload];
    return self;
}
- (void)dealloc {
    [_values release];
    [super dealloc];
}
- (void)reload {
    @synchronized(self) {
        [_values release];
        _values = [[NSMutableDictionary alloc] initWithContentsOfFile:W6SafariSettingsPath];
        if (!_values)
            _values = [[NSMutableDictionary alloc] init];
        // before 1.1 the names began with YZ
        for (NSString *old in [_values allKeys]) {
            NSString *name = [old hasPrefix:@"YZ"] ? [@"W6" stringByAppendingString:[old substringFromIndex:2]] : nil;
            if (name && ![_values objectForKey:name])
                [_values setObject:[_values objectForKey:old] forKey:name];
            if (name)
                [_values removeObjectForKey:old];
        }
        // the switch in the settings app counts for every app
        NSDictionary *main = W6Folder ? [NSDictionary dictionaryWithContentsOfFile:W6MainSettings] : nil;
        id large = [main objectForKey:@"W6LargeScripts"] ? [main objectForKey:@"W6LargeScripts"] : [main objectForKey:@"YZLargeScripts"];
        if (large)
            [_values setObject:large forKey:@"W6LargeScripts"];
        // the lists and pickers of the pages look like the rest of the system
        if (![_values objectForKey:@"W6Design"])
            [_values setObject:[NSNumber numberWithInt:W6DesignClassic] forKey:@"W6Design"];
        // and carry the blue of the system
        if (![_values objectForKey:@"W6AccentHue"])
            [_values addEntriesFromDictionary:[NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithFloat:214], @"W6AccentHue",
                                               [NSNumber numberWithFloat:0.76f], @"W6AccentSaturation", [NSNumber numberWithFloat:0.87f], @"W6AccentBrightness", nil]];
    }
}
- (id)objectForKey:(NSString *)key {
    @synchronized(self) {
        return [[[_values objectForKey:key] retain] autorelease];
    }
}
- (void)setObject:(id)value forKey:(NSString *)key {
    @synchronized(self) {
        if (value)
            [_values setObject:value forKey:key];
        else
            [_values removeObjectForKey:key];
    }
}
- (void)removeObjectForKey:(NSString *)key { [self setObject:nil forKey:key]; }
- (id)objectForKey:(NSString *)key ofClass:(Class)type {
    id value = [self objectForKey:key];
    return [value isKindOfClass:type] ? value : nil;
}
- (NSString *)stringForKey:(NSString *)key { return [self objectForKey:key ofClass:[NSString class]]; }
- (NSArray *)arrayForKey:(NSString *)key { return [self objectForKey:key ofClass:[NSArray class]]; }
- (NSDictionary *)dictionaryForKey:(NSString *)key { return [self objectForKey:key ofClass:[NSDictionary class]]; }
- (BOOL)boolForKey:(NSString *)key { return [[self objectForKey:key ofClass:[NSNumber class]] boolValue]; }
- (NSInteger)integerForKey:(NSString *)key { return [[self objectForKey:key ofClass:[NSNumber class]] integerValue]; }
- (float)floatForKey:(NSString *)key { return [[self objectForKey:key ofClass:[NSNumber class]] floatValue]; }
- (double)doubleForKey:(NSString *)key { return [[self objectForKey:key ofClass:[NSNumber class]] doubleValue]; }
- (void)setBool:(BOOL)value forKey:(NSString *)key { [self setObject:[NSNumber numberWithBool:value] forKey:key]; }
- (void)setInteger:(NSInteger)value forKey:(NSString *)key { [self setObject:[NSNumber numberWithInteger:value] forKey:key]; }
- (void)setFloat:(float)value forKey:(NSString *)key { [self setObject:[NSNumber numberWithFloat:value] forKey:key]; }
- (void)setDouble:(double)value forKey:(NSString *)key { [self setObject:[NSNumber numberWithDouble:value] forKey:key]; }
- (BOOL)synchronize {
    @synchronized(self) {
        return [_values writeToFile:W6SafariSettingsPath atomically:YES];
    }
}
@end

NSString *W6SafariHome(void) { return W6SafariData; }

static W6SafariDefaults *W6SharedDefaults(void) {
    static W6SafariDefaults *defaults;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ defaults = [[W6SafariDefaults alloc] init]; });
    return defaults;
}

void W6SafariReloadSettings(void) { [W6SharedDefaults() reload]; }

@implementation NSUserDefaults (W6Safari)
+ (NSUserDefaults *)w6_standardUserDefaults { return (NSUserDefaults *)W6SharedDefaults(); }
@end

@implementation NSBundle (W6Safari)
+ (NSBundle *)w6_mainBundle {
    static NSBundle *bundle;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ bundle = [[NSBundle bundleWithPath:W6SafariResources] retain]; });
    return bundle;
}
@end
