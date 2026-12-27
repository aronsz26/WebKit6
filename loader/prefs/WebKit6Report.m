// "Diagnostics & Report" in the settings. a bundle of its own, each has one page
#import <UIKit/UIKit.h>
#import <objc/runtime.h>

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
- (void)reloadSpecifiers;
@end

enum { TitleValueCell = 4, SwitchCell = 6, ButtonCell = 13 };

#define REPORT "/private/var/lib/webkit6/webkit6-report"

// what the program for the developer says. it may take a while, not on the main thread
static NSString *Ask(const char *command) {
    NSMutableData *said = [NSMutableData data];
    FILE *pipe = popen(command, "r");
    char bytes[4096];
    for (size_t n; pipe && (n = fread(bytes, 1, sizeof bytes, pipe)) > 0;)
        [said appendBytes:bytes length:n];
    if (pipe)
        pclose(pipe);
    NSString *text = [[[NSString alloc] initWithData:said encoding:NSUTF8StringEncoding] autorelease];
    return [text stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
}

@interface WK6DiagnosticsController : PSListController {
    NSDictionary *_numbers;
    UIAlertView *_sending;
    NSDate *_sent;
}
@end
@implementation WK6DiagnosticsController
- (void)dealloc {
    [_numbers release];
    [_sending release];
    [_sent release];
    [super dealloc];
}
- (id)specifiers {
    if (!_specifiers) {
        NSMutableArray *list = [NSMutableArray array];
        id group = [PSSpecifier groupSpecifierWithName:@"Diagnostics"];
        [group setProperty:@"Crashes of Safari in the last 7 days, and how often iOS ended it on the screen, mostly for its memory. The number is random and has nothing to do with your iPhone. Tell it to the developer when you ask for help."
                    forKey:@"footerText"];
        [list addObject:group];
        static NSString *const rows[][2] = { { @"Number", @"id" }, { @"WebKit6", @"version" }, { @"iPhone", @"model" }, { @"iOS", @"ios" }, { @"Free Space", @"freeMB" },
                                             { @"New Engine", @"engine" }, { @"Crashes", @"crashes" }, { @"Ended by iOS", @"memory" } };
        for (unsigned i = 0; i < sizeof rows / sizeof *rows; ++i) {
            id row = [PSSpecifier preferenceSpecifierNamed:rows[i][0] target:self set:NULL get:@selector(numberFor:) detail:Nil cell:TitleValueCell edit:Nil];
            [row setProperty:rows[i][1] forKey:@"key"];
            [list addObject:row];
        }
        group = [PSSpecifier groupSpecifierWithName:nil];
        [group setProperty:@"Sends the lines above to the developer once a day. Never websites, history, cookies or anything you type. They are deleted after 90 days." forKey:@"footerText"];
        [list addObject:group];
        [list addObject:[PSSpecifier preferenceSpecifierNamed:@"Share Diagnostics" target:self set:@selector(setShare:for:) get:@selector(shareFor:) detail:Nil cell:SwitchCell edit:Nil]];
        group = [PSSpecifier groupSpecifierWithName:nil];
        [group setProperty:@"Sends the lines above, the last crash reports of Safari, your WebKit6 switches and the installed packages. Web addresses are taken out. Works when Safari does not start, too."
                    forKey:@"footerText"];
        [list addObject:group];
        id button = [PSSpecifier preferenceSpecifierNamed:@"Send Report to Developer" target:self set:NULL get:NULL detail:Nil cell:ButtonCell edit:Nil];
        Ivar action = class_getInstanceVariable([PSSpecifier class], "action");
        if (action)
            *(SEL *)((char *)button + ivar_getOffset(action)) = @selector(report:);
        [list addObject:button];
        _specifiers = [list copy];
    }
    return _specifiers;
}
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    [self load];
}
- (void)load {
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSData *said = [Ask(REPORT " show") dataUsingEncoding:NSUTF8StringEncoding];
        id numbers = [said length] ? [[NSJSONSerialization JSONObjectWithData:said options:0 error:NULL] retain] : nil;
        dispatch_async(dispatch_get_main_queue(), ^{
            [_numbers autorelease];
            _numbers = numbers;
            [self reloadSpecifiers];
        });
        [pool drain];
    });
}
- (id)numberFor:(PSSpecifier *)row {
    NSString *key = [row propertyForKey:@"key"];
    id number = [_numbers objectForKey:key];
    if (!number)
        return @"";
    return [key isEqualToString:@"freeMB"] ? [NSString stringWithFormat:@"%@ MB", number] : [number description];
}
- (id)shareFor:(PSSpecifier *)row {
    (void)row;
    return [NSNumber numberWithBool:[[(id)CFPreferencesCopyAppValue(CFSTR("ShareDiagnostics"), SETTINGS) autorelease] boolValue]];
}
- (void)setShare:(id)value for:(PSSpecifier *)row {
    (void)row;
    CFPreferencesSetAppValue(CFSTR("ShareDiagnostics"), value, SETTINGS);
    CFPreferencesAppSynchronize(SETTINGS);
    // some jailbreaks only take the daily service after a restart
    if ([value boolValue])
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0), ^{
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            Ask(REPORT " diagnostics");
            [pool drain];
        });
}
- (void)tell:(NSString *)title message:(NSString *)message {
    [[[[UIAlertView alloc] initWithTitle:title message:message delegate:nil cancelButtonTitle:@"OK" otherButtonTitles:nil] autorelease] show];
}
- (void)report:(id)sender {
    (void)sender;
    if (_sent && -[_sent timeIntervalSinceNow] < 60) {
        [self tell:@"Report Already Sent" message:@"Please wait a minute before you send another one."];
        return;
    }
    UIAlertView *alert = [[[UIAlertView alloc] initWithTitle:@"Send Report?" message:@"What went wrong? Write the name of the website if it is about one." delegate:self
                                           cancelButtonTitle:@"Cancel" otherButtonTitles:@"Send", nil] autorelease];
    alert.alertViewStyle = UIAlertViewStylePlainTextInput;
    [alert textFieldAtIndex:0].placeholder = @"optional";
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
        NSString *file = [NSTemporaryDirectory() stringByAppendingPathComponent:@"webkit6-note.txt"];
        [note ? note : @"" writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:NULL];
        NSString *answer = [Ask([[NSString stringWithFormat:@REPORT " report '%@'", file] fileSystemRepresentation]) retain];
        [[NSFileManager defaultManager] removeItemAtPath:file error:NULL];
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
            else
                [self tell:@"Report Not Sent" message:@"The developer could not be reached. Check the internet connection."];
            [answer release];
        });
        [pool drain];
    });
}
@end
