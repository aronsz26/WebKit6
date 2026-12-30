// force-included into every file of the library that goes into Safari: the files of the app ask for their bundle and their settings,
// which are not Safari's
#ifdef __OBJC__
#if __has_warning("-Wcast-function-type-mismatch")
#pragma clang diagnostic ignored "-Wcast-function-type-mismatch"
#endif
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
@interface NSBundle (W6Safari)
+ (NSBundle *)w6_mainBundle;
@end
// the settings of the browser in a file of their own, with the calls of NSUserDefaults that the app uses
@interface NSUserDefaults (W6Safari)
+ (NSUserDefaults *)w6_standardUserDefaults;
@end
NSString *W6SafariHome(void);
/* what pages keep and the settings: one place for safari, one in the container of every other app */
NSString *W6DataFolder(void);
NSString *W6SettingsFile(void);
/* called before anything else asks for the places */
void W6UseFolder(NSString *folder);
#define W6SafariData W6DataFolder()
#define W6SafariSettingsPath W6SettingsFile()
#define NSHomeDirectory W6SafariHome
#define mainBundle w6_mainBundle
#define standardUserDefaults w6_standardUserDefaults
#endif
// the sandbox of safari takes no port, safari/relay stands on this one. an app of the store listens on a port of its own
const char *W6RelaySocket(void);
#define W6_RELAY_SOCKET W6RelaySocket()
#define W6_RELAY_PORT (W6RelaySocket() ? 28627 : 0)
