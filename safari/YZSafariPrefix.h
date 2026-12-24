// force-included into every file of the library that goes into Safari: the files of the app ask for their bundle and their settings,
// which are not Safari's
#ifdef __OBJC__
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
@interface NSBundle (YZSafari)
+ (NSBundle *)yz_mainBundle;
@end
// the settings of the browser in a file of their own, with the calls of NSUserDefaults that the app uses
@interface NSUserDefaults (YZSafari)
+ (NSUserDefaults *)yz_standardUserDefaults;
@end
NSString *YZSafariHome(void);
/* what pages keep and the settings: one place for safari, one in the container of every other app */
NSString *YZDataFolder(void);
NSString *YZSettingsFile(void);
/* called before anything else asks for the places */
void YZUseFolder(NSString *folder);
#define YZSafariData YZDataFolder()
#define YZSafariSettingsPath YZSettingsFile()
#define NSHomeDirectory YZSafariHome
#define mainBundle yz_mainBundle
#define standardUserDefaults yz_standardUserDefaults
#endif
// the sandbox of safari takes no port, safari/relay stands on this one. an app of the store listens on a port of its own
const char *YZRelaySocket(void);
#define YZ_RELAY_SOCKET YZRelaySocket()
#define YZ_RELAY_PORT (YZRelaySocket() ? 28627 : 0)
