#import <UIKit/UIKit.h>
#import "websix_core.h"

@class W6VideoController;
@class W6MediaPlayer;

@protocol W6VideoControllerDelegate <NSObject>
/* the user closed the player, the stream failed or the page asked for the close; the owner dismisses the controller */
- (void)videoControllerFinished:(W6VideoController *)controller failed:(BOOL)failed;
@end

/* the full screen player of a page's video or audio: the system decodes, the page sees an ordinary media
   element through the events sent to its core. AVPlayer exists from iOS 4, so one class serves every system */
@interface W6VideoController : UIViewController
@property (nonatomic, assign) id<W6VideoControllerDelegate> delegate;
@property (nonatomic, readonly) unsigned mediaID;
- (id)initWithPlayer:(W6MediaPlayer *)player title:(NSString *)title;
/* the page went on with another stream of the same video */
- (void)takePlayer:(W6MediaPlayer *)player;
- (void)play;
- (void)pause;
- (void)seekTo:(double)seconds;
/* stops the stream without telling the page, for a page that closed the player itself or a core that goes away */
- (void)shutDown;
@end
