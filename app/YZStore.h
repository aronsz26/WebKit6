#import <Foundation/Foundation.h>
#include "yozora_store.h"

/* a history or bookmark row copied out of the C store */
@interface YZRecord : NSObject {
    NSString *_url;
    NSString *_title;
    int64_t _visits;
    int64_t _timeMs;
}
@property(nonatomic, copy) NSString *url;
@property(nonatomic, copy) NSString *title;
@property(nonatomic, assign) int64_t visits;
@property(nonatomic, assign) int64_t timeMs;
@end

/* owns one yozora_store. every call into the core runs on one serial queue because the core is not thread
   safe, the lists the interface reads are touched on the main thread only */
@interface YZStore : NSObject {
    yozora_store *_store;
    dispatch_queue_t _queue;
    NSMutableArray *_bookmarks;
    NSMutableSet *_bookmarkURLs;
    NSMutableArray *_recent;
}
/* the selected durable profile directory, shared by the store and site data */
+ (NSString *)profileDirectory;
/* waits until every queued write is on disk, for the moment the app leaves the foreground */
- (void)flush;
- (NSArray *)bookmarks;
@end
