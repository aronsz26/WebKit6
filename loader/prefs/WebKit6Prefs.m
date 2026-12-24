// "Choose Apps" in the settings: one switch for each app that may use the engine
#import <UIKit/UIKit.h>

#define SETTINGS CFSTR("com.aronsz26.webkit6.safari")

@interface PSSpecifier : NSObject
+ (id)preferenceSpecifierNamed:(NSString *)name target:(id)target set:(SEL)set get:(SEL)get detail:(Class)detail cell:(int)cell edit:(Class)edit;
+ (id)groupSpecifierWithName:(NSString *)name;
- (void)setProperty:(id)value forKey:(NSString *)key;
- (id)propertyForKey:(NSString *)key;
@end
@interface PSListController : UIViewController {
    NSArray *_specifiers;
}
@end
@interface UIImage (WebKit6)
+ (UIImage *)_applicationIconImageForBundleIdentifier:(NSString *)app format:(int)format scale:(CGFloat)scale;
@end

enum { SwitchCell = 6 };

@interface WK6AppsController : PSListController
@end
@implementation WK6AppsController
// the pages of cydia need the engine of the system, and apple's own apps show theirs past UIWebView
- (NSArray *)apps {
    NSDictionary *installed = [NSDictionary dictionaryWithContentsOfFile:@"/private/var/mobile/Library/Caches/com.apple.mobile.installation.plist"];
    NSMutableArray *apps = [NSMutableArray array];
    for (NSString *kind in [NSArray arrayWithObjects:@"User", @"System", nil]) {
        NSDictionary *entries = [installed objectForKey:kind];
        for (NSString *app in entries) {
            NSDictionary *info = [entries objectForKey:app];
            BOOL system = [kind isEqualToString:@"System"];
            if ([[info objectForKey:@"SBAppTags"] containsObject:@"hidden"] || [app isEqualToString:@"com.saurik.Cydia"] || (system && [app hasPrefix:@"com.apple."]))
                continue;
            NSString *name = [info objectForKey:@"CFBundleDisplayName"];
            if (![name length])
                name = [info objectForKey:@"CFBundleName"];
            [apps addObject:[NSArray arrayWithObjects:[name length] ? name : app, app, nil]];
        }
    }
    [apps sortUsingComparator:^NSComparisonResult(NSArray *a, NSArray *b) { return [[a objectAtIndex:0] localizedCaseInsensitiveCompare:[b objectAtIndex:0]]; }];
    return apps;
}
- (id)specifiers {
    if (!_specifiers) {
        NSMutableArray *list = [NSMutableArray array];
        id group = [PSSpecifier groupSpecifierWithName:nil];
        [group setProperty:@"Close an app in the app switcher after you moved its switch." forKey:@"footerText"];
        [list addObject:group];
        for (NSArray *app in [self apps]) {
            id row = [PSSpecifier preferenceSpecifierNamed:[app objectAtIndex:0] target:self set:@selector(set:for:) get:@selector(valueFor:) detail:Nil cell:SwitchCell edit:Nil];
            [row setProperty:[@"App-" stringByAppendingString:[app objectAtIndex:1]] forKey:@"key"];
            UIImage *icon = [UIImage respondsToSelector:@selector(_applicationIconImageForBundleIdentifier:format:scale:)]
                ? [UIImage _applicationIconImageForBundleIdentifier:[app objectAtIndex:1] format:0 scale:[[UIScreen mainScreen] scale]] : nil;
            if (icon)
                [row setProperty:icon forKey:@"iconImage"];
            [list addObject:row];
        }
        _specifiers = [list copy];
    }
    return _specifiers;
}
// through the preferences and not into the file: the switches of the page before do the same, and one would undo the other
- (id)valueFor:(PSSpecifier *)row {
    id value = [(id)CFPreferencesCopyAppValue((CFStringRef)[row propertyForKey:@"key"], SETTINGS) autorelease];
    // an app nobody decided about follows the switch for all
    if (!value)
        value = [(id)CFPreferencesCopyAppValue(CFSTR("AllApps"), SETTINGS) autorelease];
    return [NSNumber numberWithBool:[value boolValue]];
}
- (void)set:(id)value for:(PSSpecifier *)row {
    CFPreferencesSetAppValue((CFStringRef)[row propertyForKey:@"key"], value, SETTINGS);
    CFPreferencesAppSynchronize(SETTINGS);
}
@end
