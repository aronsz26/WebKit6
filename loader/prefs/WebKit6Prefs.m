// the page in the settings, and behind it one switch for each app that may use the engine
#import <UIKit/UIKit.h>
#include "report_client.h"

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
- (NSArray *)loadSpecifiersFromPlistName:(NSString *)name target:(id)target;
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
        PSSpecifier *group = [PSSpecifier groupSpecifierWithName:nil];
        [group setProperty:@"After changing a switch, close the app in the app switcher and open it again." forKey:@"footerText"];
        [list addObject:group];
        for (NSArray *app in [self apps]) {
            PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[app objectAtIndex:0] target:self set:@selector(set:for:) get:@selector(valueFor:) detail:Nil cell:SwitchCell edit:Nil];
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
    if (!CFPreferencesAppSynchronize(SETTINGS))
        NSLog(@"webkit6: could not save app preferences");
}
@end

#define REPORT "/private/var/lib/webkit6/webkit6-report"

static NSString *W6SendNote(NSString *note) {
    NSData *data = [note dataUsingEncoding:NSUTF8StringEncoding];
    if (!data)
        return @"error note";
    FILE *file = tmpfile();
    if (!file)
        return @"error note";
    char reply[256];
    BOOL saved = (![data length] || fwrite([data bytes], 1, [data length], file) == [data length]) && fflush(file) == 0;
    int status = saved ? w6_report_run(REPORT, fileno(file), reply, sizeof reply) : -1;
    fclose(file);
    if (!saved)
        return @"error note";
    if (status < 0 || (status && strncmp(reply, "error ", 6)))
        return nil;
    return [NSString stringWithUTF8String:reply];
}

// the page itself, its rows are in Root.plist
@interface WK6RootController : PSListController {
    UIAlertView *_sending;
    NSDate *_sent;
}
@end
@implementation WK6RootController
- (void)dealloc {
    [_sending release];
    [_sent release];
    [super dealloc];
}
- (id)specifiers {
    if (!_specifiers) {
        // the switch had another name before 1.1
        id old = [(id)CFPreferencesCopyAppValue(CFSTR("YZLargeScripts"), SETTINGS) autorelease];
        if (old) {
            id current = [(id)CFPreferencesCopyAppValue(CFSTR("W6LargeScripts"), SETTINGS) autorelease];
            if (!current)
                CFPreferencesSetAppValue(CFSTR("W6LargeScripts"), old, SETTINGS);
            CFPreferencesSetAppValue(CFSTR("YZLargeScripts"), NULL, SETTINGS);
            if (!CFPreferencesAppSynchronize(SETTINGS))
                NSLog(@"webkit6: could not migrate script settings");
        }
        _specifiers = [[self loadSpecifiersFromPlistName:@"Root" target:self] copy];
    }
    return _specifiers;
}
- (void)tell:(NSString *)title message:(NSString *)message {
    [[[[UIAlertView alloc] initWithTitle:title message:message delegate:nil cancelButtonTitle:@"OK" otherButtonTitles:nil] autorelease] show];
}
- (void)sendReport:(id)sender {
    (void)sender;
    if (_sent && -[_sent timeIntervalSinceNow] < 60) {
        [self tell:@"Report Already Sent" message:@"Please wait a minute before you send another one."];
        return;
    }
    UIAlertView *alert = [[[UIAlertView alloc] initWithTitle:@"Send Report" message:@"What went wrong? (optional)" delegate:self
                                           cancelButtonTitle:@"Cancel" otherButtonTitles:@"Send", nil] autorelease];
    alert.alertViewStyle = UIAlertViewStylePlainTextInput;
    [alert textFieldAtIndex:0].placeholder = @"e.g. example.com stays blank";
    [alert show];
}
- (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)index {
    if (index == alert.cancelButtonIndex || _sending)
        return;
    NSString *note = [[[alert textFieldAtIndex:0].text copy] autorelease];
    _sending = [[UIAlertView alloc] initWithTitle:@"Sending Report…" message:nil delegate:nil cancelButtonTitle:nil otherButtonTitles:nil];
    [_sending show];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSString *answer = [W6SendNote(note ? note : @"") retain];
        dispatch_async(dispatch_get_main_queue(), ^{
            [_sending dismissWithClickedButtonIndex:0 animated:NO];
            [_sending release];
            _sending = nil;
            if ([answer hasPrefix:@"WK6-"]) {
                [_sent release];
                _sent = [[NSDate alloc] init];
                [self tell:@"Report Sent" message:[NSString stringWithFormat:@"Thank you! The number of your report is\n%@\n\nMention it when you ask for help.", answer]];
            } else if ([answer isEqualToString:@"error 429"])
                [self tell:@"Report Not Sent" message:@"Too many reports from this network. Try again later."];
            else if ([answer isEqualToString:@"error note"])
                [self tell:@"Report Not Sent" message:@"Your message could not be saved or read."];
            else
                [self tell:@"Report Not Sent" message:@"The developer could not be reached. Check the internet connection."];
            [answer release];
        });
        [pool drain];
    });
}
@end
