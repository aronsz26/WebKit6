#import "YZStore.h"
#import "YZStrings.h"
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

// the recent list feeds the address bar suggestions and the start page tiles
static const size_t YZRecentLimit = 128;

@implementation YZRecord
@synthesize url = _url;
@synthesize title = _title;
@synthesize visits = _visits;
@synthesize timeMs = _timeMs;

- (void)dealloc {
    [_url release];
    [_title release];
    [super dealloc];
}
@end

static YZRecord *YZRecordFromCore(const yozora_record *core) {
    YZRecord *record = [[[YZRecord alloc] init] autorelease];
    record.url = [NSString stringWithUTF8String:core->url];
    record.title = [NSString stringWithUTF8String:core->title];
    record.visits = core->visits;
    record.timeMs = core->time_ms;
    return record;
}

@interface YZStore ()
- (NSArray *)fetchWithSelector:(yozora_status (*)(yozora_store *, size_t, yozora_record *, size_t, size_t *))fetch
                        offset:(NSUInteger)offset limit:(NSUInteger)limit;
- (void)reloadBookmarks;
- (void)reloadRecent;
- (yozora_status)runOnQueue:(yozora_status (^)(void))work;
@end

@implementation YZStore

+ (NSString *)profileDirectory {
    static NSString *directory;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSFileManager *files = [NSFileManager defaultManager];
        NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
        NSString *primary = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Yozora"];
        NSArray *roots = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
        NSString *alternative = [roots count] ? [[roots objectAtIndex:0] stringByAppendingPathComponent:@"Yozora"] : nil;
        NSDictionary *mode = [NSDictionary dictionaryWithObject:[NSNumber numberWithUnsignedShort:0700] forKey:NSFilePosixPermissions];
        BOOL selected = [defaults boolForKey:@"YZDocumentsProfile"];
        if (!selected) {
            NSError *failure = nil;
            BOOL created = [files createDirectoryAtPath:primary withIntermediateDirectories:YES attributes:mode error:&failure];
            int modeError = 0;
            if (created && chmod([primary fileSystemRepresentation], 0700) != 0)
                modeError = errno;
            NSError *underlying = [[failure userInfo] objectForKey:NSUnderlyingErrorKey];
            BOOL denied = ([failure.domain isEqualToString:NSCocoaErrorDomain] && failure.code == NSFileWriteNoPermissionError)
                || ([failure.domain isEqualToString:NSPOSIXErrorDomain] && (failure.code == EACCES || failure.code == EPERM))
                || ([underlying.domain isEqualToString:NSPOSIXErrorDomain] && (underlying.code == EACCES || underlying.code == EPERM))
                || modeError == EACCES || modeError == EPERM;
            if (denied && alternative) {
                NSError *alternateError = nil;
                if ([files createDirectoryAtPath:alternative withIntermediateDirectories:YES attributes:mode error:&alternateError]
                    && chmod([alternative fileSystemRepresentation], 0700) == 0) {
                    selected = YES;
                    [defaults setBool:YES forKey:@"YZDocumentsProfile"];
                    [defaults synchronize];
                    NSLog(@"yozora: Library/Yozora is inaccessible (%@); using a separate profile in Documents/Yozora", failure);
                } else {
                    NSLog(@"yozora: Documents/Yozora is unavailable: %@ (%s)", alternateError, strerror(errno));
                }
            }
        }
        directory = [(selected && alternative ? alternative : primary) copy];
    });
    return directory;
}

// runs on the store queue
- (NSArray *)readRowsWithSelector:(yozora_status (*)(yozora_store *, size_t, yozora_record *, size_t, size_t *))fetch
                           offset:(NSUInteger)offset limit:(NSUInteger)limit {
    NSMutableArray *result = [NSMutableArray array];
    yozora_record *rows = malloc(sizeof(yozora_record) * YOZORA_STORE_PAGE_LIMIT);
    if (!rows)
        return result;
    while ([result count] < limit) {
        size_t count = 0;
        yozora_status status = fetch(_store, offset + [result count], rows, YOZORA_STORE_PAGE_LIMIT, &count);
        if (status != YOZORA_OK) {
            NSLog(@"yozora: store read failed: %s", yozora_status_string(status));
            break;
        }
        for (size_t i = 0; i < count && [result count] < limit; ++i)
            [result addObject:YZRecordFromCore(&rows[i])];
        if (count < YOZORA_STORE_PAGE_LIMIT)
            break;
    }
    free(rows);
    return result;
}

- (NSArray *)fetchWithSelector:(yozora_status (*)(yozora_store *, size_t, yozora_record *, size_t, size_t *))fetch
                        offset:(NSUInteger)offset limit:(NSUInteger)limit {
    __block NSArray *result = nil;
    dispatch_sync(_queue, ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        result = [[self readRowsWithSelector:fetch offset:offset limit:limit] retain];
        [pool drain];
    });
    return [result autorelease];
}

- (yozora_status)runOnQueue:(yozora_status (^)(void))work {
    __block yozora_status status = YOZORA_OK;
    dispatch_sync(_queue, ^{ status = work(); });
    return status;
}

- (void)reloadBookmarks {
    NSArray *rows = [self fetchWithSelector:yozora_store_bookmarks offset:0 limit:YOZORA_BOOKMARK_LIMIT];
    [_bookmarks setArray:rows];
    [_bookmarkURLs removeAllObjects];
    for (YZRecord *record in rows)
        [_bookmarkURLs addObject:record.url];
}

- (void)reloadRecent {
    [_recent setArray:[self fetchWithSelector:yozora_store_history offset:0 limit:YZRecentLimit]];
}

- (void)flush {
    dispatch_sync(_queue, ^{ });
}

- (NSArray *)bookmarks { return _bookmarks; }

- (void)dealloc {
    [self flush];
    if (_store && yozora_store_close(_store) != YOZORA_OK)
        NSLog(@"yozora: profile did not close cleanly");
    if (_queue)
        dispatch_release(_queue);
    [_bookmarks release];
    [_bookmarkURLs release];
    [_recent release];
    [super dealloc];
}
@end
