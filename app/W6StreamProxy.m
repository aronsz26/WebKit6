#include <errno.h>
#include <string.h>
#import "W6StreamProxy.h"
#import "W6Certificates.h"
#import <AVFoundation/AVFoundation.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "websix_stream_proxy.h"

// the three calls of the proxy for a local stream, over the object of core/websix_hls.h that the stream is
static int W6LocalRead(void *context, const char *name, uint64_t offset, uint8_t *out, size_t capacity, size_t *got, uint64_t *total, const char **contentType) {
    return (int)websix_hls_read((websix_hls *)context, name, offset, out, capacity, got, total, contentType);
}
static void W6LocalRetain(void *context) { websix_hls_retain((websix_hls *)context); }
static void W6LocalRelease(void *context) { websix_hls_release((websix_hls *)context); }

typedef struct {
    int references;
    int count;
    char *names[4];
    char *paths[4];
} W6FileSet;

@implementation W6StreamProxy {
    websix_proxy *_proxy;
    unsigned _generation;
}

+ (W6StreamProxy *)shared {
    static W6StreamProxy *shared = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ shared = [[W6StreamProxy alloc] init]; });
    return shared;
}

- (BOOL)ensureRunning {
    if (_proxy && websix_proxy_alive(_proxy))
        return YES;
    if (_proxy) {
        NSLog(@"webkit6: the stream proxy lost its socket, starting another");
        websix_proxy_stop(_proxy);
        _proxy = NULL;
    }
    NSString *roots = [W6Certificates rootsPath];
    if (!roots) {
        NSLog(@"webkit6: the root certificates are missing from the bundle, the stream proxy cannot start");
        return NO;
    }
    websix_proxy_config config;
    memset(&config, 0, sizeof config);
    config.ca_bundle = [roots fileSystemRepresentation];
    config.user_agent = websix_user_agent();
    // avplayer before ios 10 answers -11800 for ext-x-map, the proxy converts the segments
    config.transmux_fmp4 = [AVPlayer instancesRespondToSelector:NSSelectorFromString(@"setAutomaticallyWaitsToMinimizeStalling:")] ? 0 : 1;
#ifdef W6_RELAY_SOCKET
    config.relay_socket = W6_RELAY_SOCKET;
    config.relay_port = W6_RELAY_PORT;
#endif
    websix_proxy_status status = websix_proxy_start(&config, &_proxy);
    if (status != WEBSIX_PROXY_OK) {
        NSLog(@"webkit6: the stream proxy did not start (%d, %s)", (int)status, strerror(errno));
        _proxy = NULL;
        return NO;
    }
    ++_generation;
    return YES;
}

- (void)rootsChanged {
    @synchronized(self) {
        if (_proxy)
            websix_proxy_stop(_proxy);
        _proxy = NULL;
    }
}

- (NSURL *)proxiedURLForRequest:(const websix_media_request *)request stream:(unsigned *)stream generation:(unsigned *)generation {
    @synchronized(self) {
        if (![self ensureRunning])
            return nil;
        char local[8192];
        unsigned registered = 0;
        websix_proxy_status status = websix_proxy_register(_proxy, request->url, request->cookie, request->referer, local, sizeof local, &registered);
        if (status != WEBSIX_PROXY_OK) {
            NSLog(@"webkit6: the stream proxy refused a stream (%d)", (int)status);
            return nil;
        }
        if (stream)
            *stream = registered;
        if (generation)
            *generation = _generation;
        return [NSURL URLWithString:[NSString stringWithUTF8String:local]];
    }
}

- (NSURL *)localURLForMediaID:(unsigned)mediaID core:(websix_core *)core stream:(unsigned *)stream generation:(unsigned *)generation {
    // the core hands over a reference: the proxy keeps it for the stream, and it is let go here when the proxy takes none
    websix_hls *hls = websix_core_mse_stream(core, mediaID);
    if (!hls)
        return nil;
    @synchronized(self) {
        if (![self ensureRunning]) {
            websix_hls_release(hls);
            return nil;
        }
        char local[256];
        unsigned registered = 0;
        websix_proxy_status status = websix_proxy_register_local(_proxy, W6LocalRead, W6LocalRetain, W6LocalRelease, hls, local, sizeof local, &registered);
        if (status != WEBSIX_PROXY_OK) {
            NSLog(@"webkit6: the stream proxy refused a local stream (%d)", (int)status);
            websix_hls_release(hls);
            return nil;
        }
        if (stream)
            *stream = registered;
        if (generation)
            *generation = _generation;
        return [NSURL URLWithString:[[NSString stringWithUTF8String:local] stringByAppendingString:@WEBSIX_HLS_NAME_PLAYLIST]];
    }
}

- (void)releaseStream:(unsigned)stream generation:(unsigned)generation {
    @synchronized(self) {
        if (_proxy && generation == _generation)
            websix_proxy_release(_proxy, stream);
    }
}

@end
