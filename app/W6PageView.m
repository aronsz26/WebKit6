#import "W6PageView.h"
#import "W6SceneView.h"
#import "W6MediaPlayer.h"
#import <AVFoundation/AVFoundation.h>
#import "W6Theme.h"
#import "W6Strings.h"
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIGestureRecognizerSubclass.h>
#include "websix_zoom.h"
#include <stdlib.h>

// how much of its speed a flick keeps per millisecond. the Safari of ios 6 stops a page early, a flick takes it 500 points, and lets a block that
// scrolls in itself go on as other scroll views do, 1000 points and more. with 0.998 for both a page went 1500, and all of that had to be painted.
// WEBSIX_FLING_DECAY is for comparing pages
static float W6FlingDecay(BOOL inner) {
    static float page;
    if (inner)
        return 0.998f;
    if (!page) {
        const char *text = getenv("WEBSIX_FLING_DECAY");
        float wanted = text ? (float)atof(text) : 0;
        page = wanted > 0.9f && wanted < 1 ? wanted : 0.99f;
    }
    return page;
}
static const float W6FlingMinimumVelocity = 15.0f;
static const float W6FlingStartVelocity = 60.0f;

// the knob of a selection end: the stem lies along the line of text, the knob is on the outer side of it
@interface W6SelectionHandle : UIView {
    BOOL _isEnd;
    CGFloat _caretHeight;
}
@property(nonatomic, assign) BOOL isEnd;
@property(nonatomic, assign) CGFloat caretHeight;
@end

@implementation W6SelectionHandle
@synthesize isEnd = _isEnd;
@synthesize caretHeight = _caretHeight;

- (void)drawRect:(CGRect)rect {
    (void)rect;
    CGContextRef context = UIGraphicsGetCurrentContext();
    [[W6Theme accentColor] setFill];
    CGFloat centre = self.bounds.size.width / 2;
    CGFloat stemTop = _isEnd ? 0 : 14;
    CGContextFillRect(context, CGRectMake(centre - 1, stemTop, 2, _caretHeight));
    CGFloat knobY = _isEnd ? _caretHeight + 7 : 7;
    CGContextFillEllipseInRect(context, CGRectMake(centre - 7, knobY - 7, 14, 14));
}
@end

// the responder that the menu of a selection acts on, it has no keyboard unlike the page view that takes typed text
@interface W6SelectionMenuTarget : UIView {
    W6PageView *_page;
}
@property(nonatomic, assign) W6PageView *page;
@end

@implementation W6SelectionMenuTarget
@synthesize page = _page;
- (BOOL)canBecomeFirstResponder {
    return YES;
}
- (BOOL)canPerformAction:(SEL)action withSender:(id)sender {
    (void)sender;
    return action == @selector(copy:) || action == @selector(selectAll:) || action == @selector(shareSelection:);
}
- (void)shareSelection:(id)sender {
    (void)sender;
    [_page shareSelection];
}
- (void)copy:(id)sender {
    (void)sender;
    [_page copySelection];
}
- (void)selectAll:(id)sender {
    (void)sender;
    [_page selectEverything];
}
@end

// the keyboard talks about the text it edits through positions and ranges. the page is not mirrored here: the only text this view
// knows is what is being composed, so a position is an offset into that and nothing else
@interface W6TextPosition : UITextPosition {
@public
    NSInteger offset;
}
+ (W6TextPosition *)positionAt:(NSInteger)offset;
@end
@implementation W6TextPosition
+ (W6TextPosition *)positionAt:(NSInteger)offset {
    W6TextPosition *position = [[[W6TextPosition alloc] init] autorelease];
    position->offset = MAX((NSInteger)0, offset);
    return position;
}
@end

@interface W6TextRange : UITextRange {
    W6TextPosition *_start;
    W6TextPosition *_end;
}
+ (W6TextRange *)rangeFrom:(NSInteger)start to:(NSInteger)end;
@end
@implementation W6TextRange
+ (W6TextRange *)rangeFrom:(NSInteger)start to:(NSInteger)end {
    W6TextRange *range = [[[W6TextRange alloc] init] autorelease];
    range->_start = [[W6TextPosition positionAt:MIN(start, end)] retain];
    range->_end = [[W6TextPosition positionAt:MAX(start, end)] retain];
    return range;
}
- (void)dealloc {
    [_start release];
    [_end release];
    [super dealloc];
}
- (UITextPosition *)start { return _start; }
- (UITextPosition *)end { return _end; }
- (BOOL)isEmpty { return _start->offset == _end->offset; }
@end

static NSInteger W6OffsetOf(UITextPosition *position) {
    return [position isKindOfClass:[W6TextPosition class]] ? ((W6TextPosition *)position)->offset : 0;
}

typedef struct {
    CALayer *host;
    int x, y, width, height, scroll;
    uint64_t layer;
    CGRect frame;
} W6VideoPlace;

// the first tap waits for a second one only where a double tap zooms
@interface W6DoubleTap : UITapGestureRecognizer {
@public
    BOOL (^atOnce)(void);
}
@end
@implementation W6DoubleTap
- (void)dealloc {
    [atOnce release];
    [super dealloc];
}
- (void)touchesEnded:(NSSet *)touches withEvent:(UIEvent *)event {
    [super touchesEnded:touches withEvent:event];
    if (self.state == UIGestureRecognizerStatePossible && atOnce())
        self.state = UIGestureRecognizerStateFailed;
}
@end

@implementation W6PageView
@synthesize selectionHidden = _selectionHidden;
@synthesize core = _core;
@synthesize delegate = _delegate;

- (id)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    self.backgroundColor = [UIColor whiteColor];
    // tiles reach past the view above and below
    self.clipsToBounds = YES;
    self.opaque = YES;
    self.clearsContextBeforeDrawing = NO;
    websix_view_zoom_reset(&_zoom);
    _appliedRasterFactor = 1.0f;
    // the tiles and the video layers sit in one host that the pinch scales, the handles of a selection stay outside it at their own size
    _zoomHost = [[UIView alloc] initWithFrame:self.bounds];
    _zoomHost.userInteractionEnabled = NO;
    _zoomHost.backgroundColor = [UIColor clearColor];
    [self addSubview:_zoomHost];
    _sceneView = [[W6SceneView alloc] initWithFrame:_zoomHost.bounds];
    [_zoomHost addSubview:_sceneView];
    _zoomBoundsSize = self.bounds.size;
    // the tiles are handed to layers as they are, so no drawRect copy sits on the scroll path
    self.contentScaleFactor = [[UIScreen mainScreen] scale];
    // the second finger reaches the page only with this
    self.multipleTouchEnabled = YES;
    UIPanGestureRecognizer *pan = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(pan:)];
    // two fingers belong to the pinch
    pan.maximumNumberOfTouches = 1;
    [self addGestureRecognizer:pan];
    [pan release];
    UIPinchGestureRecognizer *pinch = [[UIPinchGestureRecognizer alloc] initWithTarget:self action:@selector(pinch:)];
    // a page such as a map can keep the two fingers, it gets them as they are
    pinch.cancelsTouchesInView = NO;
    [self addGestureRecognizer:pinch];
    [pinch release];
    UITapGestureRecognizer *tap = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tap:)];
    W6DoubleTap *doubleTap = [[W6DoubleTap alloc] initWithTarget:self action:@selector(doubleTap:)];
    doubleTap.numberOfTapsRequired = 2;
    __block W6PageView *view = self;
    doubleTap->atOnce = [^BOOL { return view->_core && !view->_touchStopped && websix_core_tap_at_once(view->_core); } copy];
    [self addGestureRecognizer:doubleTap];
    [tap requireGestureRecognizerToFail:doubleTap];
    [doubleTap release];
    [self addGestureRecognizer:tap];
    [tap release];
    UILongPressGestureRecognizer *press = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(longPress:)];
    press.minimumPressDuration = 0.5;
    [self addGestureRecognizer:press];
    [press release];
    return self;
}

- (void)dealloc {
    [_startHandle release];
    [_endHandle release];
    [_menuTarget release];
    [_shareItem release];
    [_sceneView release];
    [_marked release];
    [(id)_tokenizer release];
    [_zoomHost release];
    [_mediaLayers release];
    [_videoPlaces release];
    [super dealloc];
}

- (void)setCore:(websix_core *)core {
    _core = core;
    websix_view_zoom_reset(&_zoom);
    _zoomScrollRemainder = 0;
    [self applyZoom];
    // the core of another tab keeps the scale it was painted at, the zoom of this view starts again at 1
    if (_core)
        [self notifyRasterFactor];
    [self hideSelection];
    _inputKind = WEBSIX_INPUT_NONE;
    // a tap in another tab must not raise the keyboard of this page
    _tapTime = 0;
    if ([self isFirstResponder])
        [self resignFirstResponder];
}

- (float)zoomScale { return _zoom.scale; }

- (BOOL)flinging {
    return _flingVelocity != 0 || _flingVelocityX != 0 || _snaps[0].area || _snaps[1].area;
}

- (BOOL)active {
    return _panning || _pinching || [self flinging];
}

- (void)showScene:(websix_scene *)scene {
    [_sceneView showScene:scene];
    // the layers stand where this scene put them, before the scroll of the moment moves them
    [self measureVideos:YES];
    // where a tile is not there yet the page color shows, not white, a dark page flashed white when scrolled
    // faster than it was painted
    if (scene && !*websix_scene_error(scene)) {
        const websix_scene_layer *layers = websix_scene_layers(scene);
        unsigned count = websix_scene_layer_count(scene);
        for (unsigned i = 0; i < count; ++i) {
            if (layers[i].parent || (layers[i].background >> 24) != 0xff)
                continue;
            uint32_t color = layers[i].background;
            UIColor *ground = [UIColor colorWithRed:((color >> 16) & 255) / 255.0f green:((color >> 8) & 255) / 255.0f blue:(color & 255) / 255.0f alpha:1];
            if (![self.backgroundColor isEqual:ground])
                self.backgroundColor = ground;
            break;
        }
    }
    [self syncScrollOffset];
}

- (void)syncScrollOffset {
    if (_core)
        [_sceneView scrollWithCore:_core];
}

// where a video stands in the layer that holds it, fixed when the scene of its layout arrives. the layer follows its
// scroll node, a fixed or sticky player included, so the place needs no scroll position after that. the old place was
// worked out from the scroll of every frame and slid off a fixed player (YouTube pins its player) while the page scrolled
- (void)measureVideos:(BOOL)force {
    if (!_core)
        return;
    if (!_videoPlaces)
        _videoPlaces = [[NSMutableDictionary alloc] init];
    websix_video videos[WEBSIX_MAX_VIDEOS];
    int count = websix_core_videos(_core, videos, WEBSIX_MAX_VIDEOS);
    int scroll = websix_core_scroll_y(_core);
    NSMutableSet *present = [NSMutableSet set];
    for (int i = 0; i < count; ++i) {
        NSNumber *key = [NSNumber numberWithUnsignedInt:videos[i].id];
        [present addObject:key];
        CALayer *host = [_sceneView contentsLayerForLayerID:videos[i].layer];
        NSValue *saved = [_videoPlaces objectForKey:key];
        if (saved && !force) {
            W6VideoPlace old;
            [saved getValue:&old];
            if (old.host == host && old.x == videos[i].x && old.y == videos[i].y && old.width == videos[i].width
                && old.height == videos[i].height && old.layer == videos[i].layer)
                continue;
        }
        W6VideoPlace place;
        memset(&place, 0, sizeof(place));
        place.host = host;
        place.x = videos[i].x;
        place.y = videos[i].y;
        place.width = videos[i].width;
        place.height = videos[i].height;
        place.layer = videos[i].layer;
        place.scroll = scroll;
        CGRect box = CGRectMake(videos[i].x, videos[i].y, videos[i].width, videos[i].height);
        place.frame = host ? [host convertRect:box fromLayer:_zoomHost.layer] : box;
        [_videoPlaces setObject:[NSValue valueWithBytes:&place objCType:@encode(W6VideoPlace)] forKey:key];
    }
    for (NSNumber *key in [_videoPlaces allKeys]) {
        if (![present containsObject:key])
            [_videoPlaces removeObjectForKey:key];
    }
}

- (void)showMediaPlayers:(NSArray *)players excluding:(unsigned)fullscreenID {
    // most pages have none, and this is asked with every frame
    if (![players count] && ![_mediaLayers count])
        return;
    if (!_mediaLayers)
        _mediaLayers = [[NSMutableDictionary alloc] init];
    // a list that changed without a new scene (the first picture came) is measured here
    [self measureVideos:NO];
    int scroll = websix_core_scroll_y(_core);
    NSMutableSet *present = [NSMutableSet set];
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    for (W6MediaPlayer *player in players) {
        CALayer *layer = player.videoLayer;
        if (!layer || player.mediaID == fullscreenID)
            continue;
        NSNumber *key = [NSNumber numberWithUnsignedInt:player.mediaID];
        NSValue *saved = [_videoPlaces objectForKey:key];
        if (!saved)
            continue;
        W6VideoPlace place;
        [saved getValue:&place];
        [present addObject:key];
        // the full screen player puts the picture whole on the screen, on the page it is stretched over the rectangle
        // the page gave it, which has the proportions of the video
        if ([layer isKindOfClass:[AVPlayerLayer class]] && ![((AVPlayerLayer *)layer).videoGravity isEqualToString:AVLayerVideoGravityResize])
            ((AVPlayerLayer *)layer).videoGravity = AVLayerVideoGravityResize;
        // the cleared video rectangle exposes the picture under the tiles, while controls painted
        // later in the same tiles remain above it
        if (place.host) {
            if (layer.superlayer != place.host)
                [place.host insertSublayer:layer atIndex:0];
            if (!CGRectEqualToRect(layer.frame, place.frame))
                layer.frame = place.frame;
        } else {
            if (layer.superlayer != _zoomHost.layer)
                [_zoomHost.layer insertSublayer:layer below:_sceneView.layer];
            CGRect frame = place.frame;
            frame.origin.y += place.scroll - scroll;
            layer.frame = frame;
        }
        [_mediaLayers setObject:layer forKey:key];
    }
    for (NSNumber *key in [_mediaLayers allKeys]) {
        if (![present containsObject:key]) {
            CALayer *layer = [_mediaLayers objectForKey:key];
            // the layer of the player on the full screen belongs to that player's view since it was presented, which put the layer in its
            // stage when it loaded: taking it off its superlayer here pulled the picture out of the full screen the frame after it came up.
            // the page only forgets it, and takes it back through the loop above when the full screen is left
            if (fullscreenID == 0 || [key unsignedIntValue] != fullscreenID)
                [layer removeFromSuperlayer];
            [_mediaLayers removeObjectForKey:key];
        }
    }
    [CATransaction commit];
}

- (void)clearFrame {
    [_sceneView clearScene];
    for (CALayer *layer in [_mediaLayers allValues]) {
        if (layer.superlayer == _zoomHost.layer)
            [layer removeFromSuperlayer];
    }
    [_mediaLayers removeAllObjects];
    [_videoPlaces removeAllObjects];
}

- (void)stopFling {
    _flingVelocity = 0;
    _flingRemainder = 0;
    _flingVelocityX = 0;
    _flingRemainderX = 0;
    _snaps[0].area = _snaps[1].area = 0;
}

- (void)touchesBegan:(NSSet *)touches withEvent:(UIEvent *)event {
    if ([_delegate respondsToSelector:@selector(pageViewTouched:)])
        [_delegate pageViewTouched:self];
    // a finger that only holds a block on its way to rest lets it go on afterwards
    _snapHeld = _snaps[0].area || _snaps[1].area;
    // the last slow points of a way do not count, a tap then means the link
    _touchStopped = _snapHeld || fabsf(_flingVelocity) >= W6FlingStartVelocity || fabsf(_flingVelocityX) >= W6FlingStartVelocity;
    [self stopFling];
    [super touchesBegan:touches withEvent:event];
    if ([[event allTouches] count] > 1) {
        [self secondTouch:touches];
        return;
    }
    UITouch *touch = [touches anyObject];
    _twoTouches = NO;
    _firstTouch = touch;
    _secondTouch = nil;
    // a page finds out about the finger when it comes down, a button of a game is held. a finger that only stops the page is not for it
    if (!_core || _touchStopped || [touch.view isKindOfClass:[W6SelectionHandle class]])
        return;
    CGPoint point = [self viewportPointForScreenPoint:[touch locationInView:self]];
    _touchPoint = point;
    _touchOpen = YES;
    websix_core_touch(_core, 0, (int)lroundf(point.x), (int)lroundf(point.y));
}

// a finger came down beside one that is there, or both at once
- (void)secondTouch:(NSSet *)touches {
    if (!_core || _touchStopped || _pressing || (_panning && !websix_core_touch_claimed(_core)))
        return;
    for (UITouch *touch in touches) {
        if ([touch.view isKindOfClass:[W6SelectionHandle class]])
            continue;
        CGPoint point = [self viewportPointForScreenPoint:[touch locationInView:self]];
        if (!_touchOpen) {
            _firstTouch = touch;
            _touchPoint = point;
            _touchOpen = YES;
            [self sendTouch:0 second:_secondTouch ? 4 : -1];
        } else if (!_secondTouch && touch != _firstTouch) {
            _secondTouch = touch;
            _secondPoint = point;
            _twoTouches = YES;
            [self sendTouch:4 second:0];
        }
    }
}

- (void)sendTouch:(int)phase second:(int)second {
    websix_core_two_touches(_core, phase, (int)lroundf(_touchPoint.x), (int)lroundf(_touchPoint.y), second, (int)lroundf(_secondPoint.x), (int)lroundf(_secondPoint.y));
}

- (void)touchesMoved:(NSSet *)touches withEvent:(UIEvent *)event {
    [super touchesMoved:touches withEvent:event];
    // one finger alone is told by the pan
    if (!_twoTouches || !_core)
        return;
    BOOL first = _touchOpen && !_panning && [touches containsObject:_firstTouch];
    BOOL second = _secondTouch && [touches containsObject:_secondTouch];
    if (first)
        _touchPoint = [self viewportPointForScreenPoint:[_firstTouch locationInView:self]];
    if (second)
        _secondPoint = [self viewportPointForScreenPoint:[_secondTouch locationInView:self]];
    if (first || second)
        [self sendTouch:first ? 1 : _touchOpen ? 4 : -1 second:second ? 1 : _secondTouch ? 4 : -1];
}

// of two fingers these left the glass
- (void)leaveTouches:(NSSet *)touches phase:(int)phase {
    BOOL first = _touchOpen && !_panning && [touches containsObject:_firstTouch];
    BOOL second = _secondTouch && [touches containsObject:_secondTouch];
    if (_core && (first || second))
        [self sendTouch:first ? phase : _touchOpen ? 4 : -1 second:second ? phase : _secondTouch ? 4 : -1];
    if (first)
        _touchOpen = NO;
    if (second)
        _secondTouch = nil;
}

- (void)endTouchWithPhase:(int)phase {
    if (_secondTouch) {
        if (_core)
            [self sendTouch:_touchOpen ? phase : -1 second:phase];
        _secondTouch = nil;
        _touchOpen = NO;
        return;
    }
    if (_touchOpen && _core)
        websix_core_touch(_core, phase, (int)lroundf(_touchPoint.x), (int)lroundf(_touchPoint.y));
    _touchOpen = NO;
}

// a recognizer that took the touch acts on it in the same turn or it is nobody's
- (void)dropTouch {
    if (!_panning && !_pressing && !_twoTouches)
        [self endTouchWithPhase:3];
}

- (void)touchesEnded:(NSSet *)touches withEvent:(UIEvent *)event {
    [super touchesEnded:touches withEvent:event];
    if (_twoTouches)
        [self leaveTouches:touches phase:2];
    else if (!_panning && !_pressing) {
        _touchPoint = [self viewportPointForScreenPoint:[[touches anyObject] locationInView:self]];
        [self endTouchWithPhase:2];
    }
    [self resumeSnap];
}

// a recognizer took the touch. a pan stops the way again when it begins and finds the place itself at its end
- (void)touchesCancelled:(NSSet *)touches withEvent:(UIEvent *)event {
    [super touchesCancelled:touches withEvent:event];
    if (_twoTouches)
        [self leaveTouches:touches phase:3];
    [self performSelector:@selector(dropTouch) withObject:nil afterDelay:0 inModes:@[NSRunLoopCommonModes]];
    if (!_pressing)
        [self resumeSnap];
}

- (void)resumeSnap {
    if (_snapHeld && !_panning && !_pinching) {
        [self snapVertical:NO velocity:0];
        [self snapVertical:YES velocity:0];
        _flingTime = 0;
    }
    _snapHeld = NO;
}

// a page can name the places a block comes to rest at, such as the cards of a gallery. starts the way there
- (BOOL)snapVertical:(BOOL)vertical velocity:(float)velocity {
    if (!_core || _zoom.scale > 1.0f)
        return NO;
    int target = 0, x = 0, y = 0;
    float glide = velocity / (-logf(W6FlingDecay(vertical ? _innerY : _innerX)) * 1000.0f);
    uint64_t area = websix_core_snap_target(_core, (int)lroundf(_gesturePoint.x), (int)lroundf(_gesturePoint.y), vertical, glide, velocity, &target);
    if (!area || !websix_core_scroll_offset(_core, area, &x, &y))
        return NO;
    int from = vertical ? y : x;
    if (from == target)
        return YES;
    W6Snap *snap = &_snaps[vertical ? 1 : 0];
    snap->area = area;
    snap->target = target;
    snap->distance = from - target;
    // it keeps the speed of the finger where that carries it there in good time and never runs past
    float natural = velocity / (target - from);
    snap->rate = MAX(6.0f, MIN(natural, 14.0f));
    snap->push = natural > 0 ? (target - from) * MIN(natural, 14.0f) + snap->rate * snap->distance : snap->rate * snap->distance;
    snap->time = 0;
    snap->stuck = 0;
    return YES;
}

- (void)advanceSnap:(W6Snap *)snap vertical:(BOOL)vertical elapsed:(float)elapsed {
    int x = 0, y = 0;
    if (!websix_core_scroll_offset(_core, snap->area, &x, &y)) {
        snap->area = 0;
        return;
    }
    snap->time += elapsed;
    float left = (snap->distance + snap->push * snap->time) * expf(-snap->rate * snap->time);
    int from = vertical ? y : x;
    int step = (fabsf(left) < 0.5f || snap->time > 2 ? snap->target : (int)lroundf(snap->target + left)) - from;
    int usedX = 0, usedY = 0;
    if (step) {
        [self scrollByX:vertical ? 0 : step y:vertical ? step : 0 usedX:&usedX usedY:&usedY];
        if (usedX || usedY) {
            [self syncScrollOffset];
            [_delegate pageViewDidScroll:self];
        }
    }
    snap->stuck = step && !usedX && !usedY ? snap->stuck + 1 : 0;
    if (from + step == snap->target ? snap->time > 0.1f && fabsf(left) < 0.5f : snap->time > 2.5f)
        snap->area = 0;
    if (snap->stuck > 2)
        snap->area = 0;
}

// the bars over the page go before it on the way down and come back after it on the way up
- (int)scrollPageBy:(int)step {
    BOOL bars = [_delegate respondsToSelector:@selector(pageView:moveBarsBy:)];
    int moved = bars && step > 0 ? [_delegate pageView:self moveBarsBy:step] : 0;
    if (step != moved)
        moved += websix_core_scroll(_core, step - moved);
    if (bars && step < 0 && moved != step)
        moved += [_delegate pageView:self moveBarsBy:step - moved];
    return moved;
}

// moves what is under the finger: a block that scrolls on its own takes what it can, the page the rest.
// returns how much of each direction was used so a drag against an end answers at once. an enlarged view
// moves over the viewport first
- (void)scrollByX:(int)x y:(int)y usedX:(int *)usedX usedY:(int *)usedY {
    float scale = _zoom.scale;
    CGPoint point = _gesturePoint;
    if (scale > 1.0f) {
        float px, py;
        websix_view_zoom_to_viewport(&_zoom, point.x, point.y, &px, &py);
        point = CGPointMake(px, py);
    }
    // the block gets whole points of the page: a drag of 3 screen points at scale 3 is one
    int blockX = (int)lroundf(x / scale), blockY = (int)lroundf(y / scale);
    int restX = blockX, restY = blockY;
    if (blockX || blockY)
        websix_core_scroll_inner(_core, (int)lroundf(point.x), (int)lroundf(point.y), blockX, blockY, &restX, &restY);
    // a block that met its end leaves the way to the page, which then stops as a page does
    if (blockX)
        _innerX = restX != blockX;
    if (blockY)
        _innerY = restY != blockY;
    if (scale <= 1.0f) {
        int moved = restY ? [self scrollPageBy:restY] : 0;
        *usedX = x - restX;
        *usedY = (y - restY) + moved;
        return;
    }
    float screenX = x - (blockX - restX) * scale;
    float screenY = y - (blockY - restY) * scale;
    CGSize size = self.bounds.size;
    float pageX = 0, pageY = 0;
    websix_view_zoom_pan(&_zoom, screenX, screenY, size.width, size.height, &pageX, &pageY);
    [self applyZoom];
    // the page scrolls in whole points, the part of a point that is left waits for the next move
    float wanted = pageY + _zoomScrollRemainder;
    int step = (int)wanted;
    int moved = step ? [self scrollPageBy:step] : 0;
    float unusedY = 0;
    if (moved == step)
        _zoomScrollRemainder = wanted - step;
    else {
        _zoomScrollRemainder = 0;
        unusedY = wanted - moved;
    }
    *usedX = x - (int)lroundf(pageX * scale);
    *usedY = y - (int)lroundf(unusedY * scale);
}

// the drag reaches the page as touch events too, a zoomed view maps the finger back to the viewport point
- (void)deliverTouchForPan:(UIPanGestureRecognizer *)gesture {
    CGPoint point = [gesture locationInView:self];
    if (_zoom.scale > 1.0f) {
        float px, py;
        websix_view_zoom_to_viewport(&_zoom, point.x, point.y, &px, &py);
        point = CGPointMake(px, py);
    }
    switch (gesture.state) {
    case UIGestureRecognizerStateBegan: {
        CGPoint origin = _gesturePoint;
        if (_zoom.scale > 1.0f) {
            float px, py;
            websix_view_zoom_to_viewport(&_zoom, origin.x, origin.y, &px, &py);
            origin = CGPointMake(px, py);
        }
        if (!_touchOpen)
            websix_core_touch(_core, 0, (int)lroundf(origin.x), (int)lroundf(origin.y));
        _touchOpen = YES;
        websix_core_touch(_core, 1, (int)lroundf(point.x), (int)lroundf(point.y));
        break;
    }
    case UIGestureRecognizerStateChanged:
        _touchPoint = point;
        if (_secondTouch)
            [self sendTouch:1 second:4];
        else
            websix_core_touch(_core, 1, (int)lroundf(point.x), (int)lroundf(point.y));
        break;
    case UIGestureRecognizerStateEnded:
        _touchPoint = point;
        if (_secondTouch)
            [self sendTouch:2 second:4];
        else
            websix_core_touch(_core, 2, (int)lroundf(point.x), (int)lroundf(point.y));
        _touchOpen = NO;
        break;
    case UIGestureRecognizerStateCancelled:
    case UIGestureRecognizerStateFailed:
        websix_core_touch(_core, 3, (int)lroundf(point.x), (int)lroundf(point.y));
        _touchOpen = NO;
        break;
    default:
        break;
    }
}

- (void)pan:(UIPanGestureRecognizer *)gesture {
    if (!_core)
        return;
    CGPoint translation = [gesture translationInView:self];
    if (gesture.state == UIGestureRecognizerStateBegan) {
        [self stopFling];
        _panLast = 0;
        _panLastX = 0;
        _zoomScrollRemainder = 0;
        _panning = YES;
        // the recognizer starts after the finger moved a little, the touch itself began where the gesture says
        _gesturePoint = [gesture locationInView:self];
        _gesturePoint.x -= translation.x;
        _gesturePoint.y -= translation.y;
    }
    [self deliverTouchForPan:gesture];
    // a page that called preventDefault on its touch events moves what is under the finger itself, such as the feed of Shorts
    if ((gesture.state == UIGestureRecognizerStateBegan || gesture.state == UIGestureRecognizerStateChanged) && websix_core_touch_claimed(_core)) {
        _panLastX = translation.x;
        _panLast = translation.y;
    } else if (gesture.state == UIGestureRecognizerStateBegan || gesture.state == UIGestureRecognizerStateChanged) {
        int wantedX = (int)lroundf(_panLastX - translation.x);
        int wantedY = (int)lroundf(_panLast - translation.y);
        int usedX = 0, usedY = 0;
        [self scrollByX:wantedX y:wantedY usedX:&usedX usedY:&usedY];
        // the rounding remainder carries over, a move cut short at an end is dropped
        _panLastX = usedX == wantedX ? _panLastX - usedX : translation.x;
        _panLast = usedY == wantedY ? _panLast - usedY : translation.y;
        if (usedX || usedY) {
            [self syncScrollOffset];
            [_delegate pageViewDidScroll:self];
        }
    } else if (gesture.state == UIGestureRecognizerStateEnded) {
        _panning = NO;
        CGPoint velocity = [gesture velocityInView:self];
        float vy = -velocity.y;
        float vx = -velocity.x;
        // a page that moved with the finger gets no fling on top of its own motion
        if (websix_core_touch_claimed(_core))
            vy = vx = 0;
        if (fabsf(vy) >= W6FlingStartVelocity || fabsf(vx) >= W6FlingStartVelocity) {
            _flingVelocity = fabsf(vy) >= W6FlingStartVelocity ? vy : 0;
            _flingVelocityX = fabsf(vx) >= W6FlingStartVelocity ? vx : 0;
            _flingRemainder = 0;
            _flingRemainderX = 0;
            _flingTime = 0;
        }
        if (!websix_core_touch_claimed(_core)) {
            BOOL still = ![self flinging];
            if ([self snapVertical:NO velocity:_flingVelocityX])
                _flingVelocityX = 0;
            if ([self snapVertical:YES velocity:_flingVelocity])
                _flingVelocity = 0;
            if (still)
                _flingTime = 0;
        }
    } else {
        _panning = NO;
    }
}

- (void)advanceFlingAtTime:(CFTimeInterval)time {
    if (!_core || ![self flinging])
        return;
    if (_flingTime == 0) {
        _flingTime = time;
        return;
    }
    float elapsed = (float)(time - _flingTime);
    _flingTime = time;
    if (elapsed <= 0 || elapsed > 0.25f)
        elapsed = 1.0f / 60.0f;
    for (int i = 0; i < 2; i++) {
        if (_snaps[i].area)
            [self advanceSnap:&_snaps[i] vertical:i == 1 elapsed:elapsed];
    }
    if (![self flinging])
        return;
    _flingRemainder += _flingVelocity * elapsed;
    _flingRemainderX += _flingVelocityX * elapsed;
    int stepX = (int)_flingRemainderX;
    int stepY = (int)_flingRemainder;
    if (stepX || stepY) {
        _flingRemainderX -= stepX;
        _flingRemainder -= stepY;
        int usedX = 0, usedY = 0;
        [self scrollByX:stepX y:stepY usedX:&usedX usedY:&usedY];
        // an axis that met its end stops, the other goes on
        if (stepY && usedY == 0) {
            _flingVelocity = 0;
            _flingRemainder = 0;
        }
        if (stepX && usedX == 0) {
            _flingVelocityX = 0;
            _flingRemainderX = 0;
        }
        if (usedX || usedY) {
            [self syncScrollOffset];
            [_delegate pageViewDidScroll:self];
        }
        if (![self flinging])
            return;
    }
    _flingVelocity *= powf(W6FlingDecay(_innerY), elapsed * 1000.0f);
    _flingVelocityX *= powf(W6FlingDecay(_innerX), elapsed * 1000.0f);
    if (fabsf(_flingVelocity) < W6FlingMinimumVelocity)
        _flingVelocity = 0;
    if (fabsf(_flingVelocityX) < W6FlingMinimumVelocity)
        _flingVelocityX = 0;
    if (![self flinging])
        [self stopFling];
}

#pragma mark zoom

// the host is scaled about its centre, the transform puts the viewport point (x, y) of the zoom at the corner of the view
- (void)applyZoom {
    CGSize size = self.bounds.size;
    float scale = _zoom.scale;
    CGAffineTransform transform = CGAffineTransformIdentity;
    if (scale > 1.0f)
        transform = CGAffineTransformMake(scale, 0, 0, scale, -_zoom.x * scale - size.width / 2 * (1 - scale), -_zoom.y * scale - size.height / 2 * (1 - scale));
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _zoomHost.transform = transform;
    [CATransaction commit];
}

- (float)rasterFactor {
    static float memoryLimit;
    if (memoryLimit < 1.0f) {
        // 512 mb devices have room for the screen scale but not twice as many pixels per side
        websix_device device;
        websix_device_info(&device);
        memoryLimit = device.memory_mb >= 900 ? 2.0f : 1.0f;
    }
    return websix_view_zoom_raster_factor(_zoom.scale, MIN(memoryLimit, 4.0f / self.contentScaleFactor));
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    if (!self.window)
        return;
    CGFloat scale = self.window.screen.scale;
    _sceneView.contentScaleFactor = scale;
    if (self.contentScaleFactor != scale) {
        self.contentScaleFactor = scale;
        _appliedRasterFactor = 0;
        [self notifyRasterFactor];
    }
}

- (void)notifyRasterFactor {
    float factor = [self rasterFactor];
    if (factor == _appliedRasterFactor)
        return;
    _appliedRasterFactor = factor;
    [_delegate pageViewDidChangeRasterFactor:self];
}

- (void)resetZoom {
    _pinching = NO;
    websix_view_zoom_reset(&_zoom);
    _zoomScrollRemainder = 0;
    [self applyZoom];
    [self notifyRasterFactor];
}

- (void)alignZoomToTop {
    _zoom.y = 0;
    _zoomScrollRemainder = 0;
    [self applyZoom];
}

- (CGPoint)screenPointForViewportPoint:(CGPoint)point {
    float x, y;
    websix_view_zoom_to_screen(&_zoom, point.x, point.y, &x, &y);
    return CGPointMake(x, y);
}

- (CGPoint)viewportPointForScreenPoint:(CGPoint)point {
    float x, y;
    websix_view_zoom_to_viewport(&_zoom, point.x, point.y, &x, &y);
    return CGPointMake(x, y);
}

// the window changed: a keyboard shortens it and a rotation swaps its sides. the view keeps its scale where
// the viewport has room for it
- (void)layoutSubviews {
    [super layoutSubviews];
    CGSize size = self.bounds.size;
    if (CGSizeEqualToSize(size, _zoomBoundsSize))
        return;
    BOOL turned = fabs(size.width - _zoomBoundsSize.width) >= 1;
    _zoomBoundsSize = size;
    _zoomHost.transform = CGAffineTransformIdentity;
    _zoomHost.frame = self.bounds;
    if (turned) {
        websix_view_zoom_reset(&_zoom);
        _zoomScrollRemainder = 0;
    } else {
        websix_view_zoom_pan(&_zoom, 0, 0, size.width, size.height, NULL, NULL);
    }
    [self applyZoom];
}

// the fingers spread the picture about the point between them, the layout is not touched so a pinch only
// changes what is shown
- (void)pinch:(UIPinchGestureRecognizer *)gesture {
    if (!_core)
        return;
    CGPoint focal = [gesture locationInView:self];
    if (gesture.state == UIGestureRecognizerStateBegan)
        _pagePinch = _secondTouch && websix_core_pinch_claimed(_core);
    if (_pagePinch) {
        // the page zooms what it shows itself, only its fingers are for it
        if (gesture.state == UIGestureRecognizerStateBegan) {
            [self stopFling];
            [self hideSelection];
        }
        return;
    }
    switch (gesture.state) {
    case UIGestureRecognizerStateBegan:
        [self stopFling];
        [self endTouchWithPhase:3];
        [self hideSelection];
        _pinching = YES;
        _pinchStart = _zoom;
        _pinchStartFocal = focal;
        _pinchScrolled = 0;
        _pinchPageZoom = websix_core_page_zoom(_core);
        _zoomScrollRemainder = 0;
        // fall through: the first change is part of the same gesture
    case UIGestureRecognizerStateChanged: {
        CGSize size = self.bounds.size;
        float scrollY = 0;
        websix_view_zoom_pinch(&_pinchStart, _pinchStartFocal.x, _pinchStartFocal.y, (float)gesture.scale, focal.x, focal.y, size.width, size.height, &_zoom, &scrollY);
        [self applyZoom];
        // zooming out of a view that sat low in the viewport asks the page to scroll, the rows under the fingers stay under them
        int target = (int)lroundf(scrollY);
        if (target != _pinchScrolled) {
            _pinchScrolled += websix_core_scroll(_core, target - _pinchScrolled);
            [self syncScrollOffset];
            [_delegate pageViewDidScroll:self];
        }
        break;
    }
    case UIGestureRecognizerStateEnded: {
        _pinching = NO;
        // a picture cannot be smaller than the view, so fingers drawn together from the page itself, or spread over a page the layout of which
        // was shrunk, change the zoom of the layout: a page that is wider than the view (a fixed 800 point page without a viewport tag, as
        // Speedometer 2.0 is) shows whole, and spreading brings the layout back to 100 percent, as Safari does
        float spread = (float)gesture.scale;
        BOOL fromPage = _pinchStart.scale < 1.001f;
        BOOL shrinking = fromPage && spread < 0.97f;
        BOOL restoring = fromPage && spread > 1.03f && _pinchPageZoom < 100;
        if (shrinking || restoring) {
            int target = websix_zoom_clamp_fit((int)lroundf(_pinchPageZoom * spread));
            if (restoring && target > 100)
                target = 100;
            if (target != _pinchPageZoom)
                websix_core_set_page_zoom(_core, target, (int)lroundf(_pinchStartFocal.y));
            websix_view_zoom_reset(&_zoom);
        }
        // a picture that is hardly enlarged is the page itself, the tiles are not painted again for a few percent
        if (_zoom.scale < 1.03f)
            websix_view_zoom_reset(&_zoom);
        [self applyZoom];
        [self notifyRasterFactor];
        break;
    }
    default:
        _pinching = NO;
        websix_view_zoom_reset(&_zoom);
        [self applyZoom];
        [self notifyRasterFactor];
        break;
    }
}

- (void)doubleTap:(UITapGestureRecognizer *)gesture {
    if (!_core || _pinching || _panning)
        return;
    // a busy page answered late: both taps are for it
    if (!_touchStopped && !_selectionActive && websix_core_tap_at_once(_core)) {
        [self tap:gesture];
        [self tap:gesture];
        return;
    }
    [self stopFling];
    [self endTouchWithPhase:3];
    if (_selectionActive) {
        [self clearSelection];
        return;
    }
    CGPoint point = [gesture locationInView:self];
    CGSize size = self.bounds.size;
    websix_view_zoom_double_tap(&_zoom, point.x, point.y, size.width, size.height);
    _zoomScrollRemainder = 0;
    [self applyZoom];
    [self notifyRasterFactor];
}

- (void)tap:(UITapGestureRecognizer *)gesture {
    if (_touchStopped) {
        _touchStopped = NO;
        [self endTouchWithPhase:3];
        return;
    }
    // a tap takes the selection away, it does not follow a link under it
    if (_selectionActive) {
        [self endTouchWithPhase:3];
        [self clearSelection];
        return;
    }
    // the tap ends the touch of the page itself
    _touchOpen = NO;
    [_delegate pageView:self tappedAtPoint:[self viewportPointForScreenPoint:[gesture locationInView:self]]];
    _tapTime = CACurrentMediaTime();
    [self updateInput];
}

- (void)updateInput {
    websix_input_kind kind = _core ? websix_core_input_kind(_core) : WEBSIX_INPUT_NONE;
    BOOL editing = [self isFirstResponder];
    if (kind == WEBSIX_INPUT_NONE) {
        _inputKind = kind;
        [self endComposition];
        if (editing)
            [self resignFirstResponder];
        return;
    }
    if (!editing && CACurrentMediaTime() - _tapTime > 1.0)
        return;
    BOOL changed = kind != _inputKind;
    _inputKind = kind;
    if (!editing)
        [self becomeFirstResponder];
    else if (changed)
        [self reloadInputViews];
}

#pragma mark selection

- (void)longPress:(UILongPressGestureRecognizer *)gesture {
    if (!_core)
        return;
    _pressing = gesture.state == UIGestureRecognizerStateBegan || gesture.state == UIGestureRecognizerStateChanged;
    if (!_pressing)
        [self resumeSnap];
    CGPoint point = [self viewportPointForScreenPoint:[gesture locationInView:self]];
    if (gesture.state == UIGestureRecognizerStateBegan) {
        [self stopFling];
        _selectionAnchor = point;
        _tapTime = CACurrentMediaTime();
        _selectionMenuWanted = NO;
        [[UIMenuController sharedMenuController] setMenuVisible:NO animated:NO];
        // a link or an image under the finger opens its own sheet, other text is selected by the core
        websix_core_long_press(_core, (int)lroundf(point.x), (int)lroundf(point.y));
    } else if (gesture.state == UIGestureRecognizerStateChanged) {
        // a page that still has the finger follows it, else the selection runs from the word it started on to the word under it
        if (_touchOpen)
            websix_core_touch(_core, 1, (int)lroundf(point.x), (int)lroundf(point.y));
        websix_core_select_range(_core, (int)lroundf(_selectionAnchor.x), (int)lroundf(_selectionAnchor.y), (int)lroundf(point.x), (int)lroundf(point.y));
    } else if (gesture.state == UIGestureRecognizerStateEnded) {
        _touchOpen = NO;
        _tapTime = CACurrentMediaTime();
        _selectionMenuWanted = YES;
        // a finger held on a checkbox or a button is a slow tap: nothing was selected, so the release clicks it, as Safari does
        websix_core_long_press_release(_core, (int)lroundf(_selectionAnchor.x), (int)lroundf(_selectionAnchor.y));
        [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(offerPaste) object:nil];
        [self performSelector:@selector(offerPaste) withObject:nil afterDelay:0.3];
    } else {
        _touchPoint = point;
        [self endTouchWithPhase:3];
    }
}

- (W6SelectionHandle *)makeHandleIsEnd:(BOOL)isEnd {
    W6SelectionHandle *handle = [[[W6SelectionHandle alloc] initWithFrame:CGRectMake(0, 0, 44, 60)] autorelease];
    handle.isEnd = isEnd;
    handle.backgroundColor = [UIColor clearColor];
    handle.opaque = NO;
    // the tiles are layers added later, the handles stay above them
    handle.layer.zPosition = 100;
    UIPanGestureRecognizer *drag = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(dragHandle:)];
    [handle addGestureRecognizer:drag];
    [drag release];
    [self addSubview:handle];
    return handle;
}

- (void)dragHandle:(UIPanGestureRecognizer *)gesture {
    if (!_core || !_selectionActive)
        return;
    W6SelectionHandle *handle = (W6SelectionHandle *)gesture.view;
    websix_selection selection;
    if (!websix_core_selection(_core, &selection))
        return;
    if (gesture.state == UIGestureRecognizerStateBegan)
        [[UIMenuController sharedMenuController] setMenuVisible:NO animated:NO];
    CGFloat scroll = (CGFloat)websix_core_scroll_y(_core);
    CGPoint finger = [gesture locationInView:self];
    // the dragged end aims from the knob to the middle of its line on the screen, then everything goes to the viewport
    CGFloat aimOffset = 7 + handle.caretHeight / 2;
    CGPoint fingerPage = [self viewportPointForScreenPoint:finger];
    CGPoint aimPage = [self viewportPointForScreenPoint:CGPointMake(finger.x, finger.y + (handle.isEnd ? -aimOffset : aimOffset))];
    // the end that stays: the middle of the line at the other end, and the dragged end aims at the line above or below the knob
    CGPoint fixed = handle.isEnd ? CGPointMake(selection.start_x + 1, selection.start_y + selection.start_height / 2.0f - scroll)
                                 : CGPointMake(selection.end_x - 1, selection.end_y + selection.end_height / 2.0f - scroll);
    websix_core_select_range(_core, (int)lroundf(fixed.x), (int)lroundf(fixed.y), (int)lroundf(fingerPage.x), (int)lroundf(aimPage.y));
    if (gesture.state == UIGestureRecognizerStateEnded)
        _selectionMenuWanted = YES;
}

- (void)hideSelection {
    _selectionActive = NO;
    _selectionMenuWanted = NO;
    _startHandle.hidden = YES;
    _endHandle.hidden = YES;
    [[UIMenuController sharedMenuController] setMenuVisible:NO animated:NO];
}

- (void)clearSelection {
    [self hideSelection];
    if (_core)
        websix_core_select_clear(_core);
}

- (BOOL)canPerformAction:(SEL)action withSender:(id)sender {
    if (action == @selector(paste:))
        return [self isFirstResponder] && [[UIPasteboard generalPasteboard] containsPasteboardTypes:UIPasteboardTypeListString];
    if (action == @selector(cut:))
        return _selectionActive && [self isFirstResponder];
    if (action == @selector(selectAll:))
        return _selectionActive || [self isFirstResponder];
    if (action == @selector(copy:) || action == @selector(shareSelection:))
        return _selectionActive;
    return [super canPerformAction:action withSender:sender];
}

- (void)copy:(id)sender { (void)sender; [self copySelection]; }
- (void)selectAll:(id)sender { (void)sender; [self selectEverything]; }
- (void)shareSelection:(id)sender { (void)sender; [self shareSelection]; }

// the text goes in at the caret or in place of what is selected, as if it was typed
- (void)paste:(id)sender {
    (void)sender;
    NSString *text = [UIPasteboard generalPasteboard].string;
    // a line break is the return key, in a field of one line it would send the form
    if (_core && websix_core_input_kind(_core) != WEBSIX_INPUT_MULTILINE) {
        NSCharacterSet *breaks = [NSCharacterSet characterSetWithCharactersInString:@"\r\n"];
        text = [text stringByTrimmingCharactersInSet:breaks];
        text = [text stringByReplacingOccurrencesOfString:@"\r\n" withString:@" "];
        text = [[text componentsSeparatedByCharactersInSet:breaks] componentsJoinedByString:@" "];
    }
    if (![text length])
        return;
    [self hideSelection];
    [self insertText:text];
}
// the text in websix_selection is cut short, this is all of it
- (NSString *)selectedText {
    char *bytes = _core ? websix_core_selection_text(_core) : NULL;
    NSString *text = bytes ? [NSString stringWithUTF8String:bytes] : nil;
    free(bytes);
    return text;
}
- (void)cut:(id)sender {
    (void)sender;
    NSString *text = [self selectedText];
    if (![text length])
        return;
    [UIPasteboard generalPasteboard].string = text;
    [self hideSelection];
    websix_core_delete_backward(_core);
}

// a finger held in a field where no word lies under it: the menu comes at the finger, for the paste
- (void)offerPaste {
    if (_selectionActive || ![self isFirstResponder] || !_core || websix_core_input_kind(_core) == WEBSIX_INPUT_NONE)
        return;
    _selectionMenuWanted = NO;
    CGPoint place = [self screenPointForViewportPoint:_selectionAnchor];
    UIMenuController *menu = [UIMenuController sharedMenuController];
    menu.menuItems = nil;
    [menu setTargetRect:CGRectMake(place.x - 20, place.y - 14, 40, 28) inView:self];
    [menu setMenuVisible:YES animated:YES];
}

- (void)copySelection {
    NSString *text = [self selectedText];
    if ([text length])
        [UIPasteboard generalPasteboard].string = text;
    [self clearSelection];
}

// the page of the share sheet is the controller's, the text and the place of the selection are all it needs
- (void)shareSelection {
    NSString *text = [self selectedText];
    if (![text length])
        return;
    CGRect place = CGRectMake(_selectionTarget.origin.x, _selectionTarget.origin.y, MAX((CGFloat)1, _selectionTarget.size.width), MAX((CGFloat)1, _selectionTarget.size.height));
    [self clearSelection];
    if (text)
        [_delegate pageView:self shareText:text fromRect:place];
}

- (void)selectEverything {
    if (_core)
        websix_core_select_all(_core);
    _selectionMenuWanted = YES;
}

- (void)updateSelection {
    websix_selection selection;
    if (_selectionHidden) {
        if (_selectionActive)
            [self hideSelection];
        return;
    }
    if (!_core || !websix_core_selection(_core, &selection)) {
        if (_selectionActive)
            [self hideSelection];
        return;
    }
    if (!_startHandle) {
        _startHandle = [[self makeHandleIsEnd:NO] retain];
        _endHandle = [[self makeHandleIsEnd:YES] retain];
        _menuTarget = [[W6SelectionMenuTarget alloc] initWithFrame:CGRectMake(0, 0, 1, 1)];
        ((W6SelectionMenuTarget *)_menuTarget).page = self;
        _menuTarget.hidden = YES;
        [self addSubview:_menuTarget];
    }
    _selectionActive = YES;
    CGFloat scroll = (CGFloat)websix_core_scroll_y(_core);
    CGFloat startTop = selection.start_y - scroll;
    CGFloat endTop = selection.end_y - scroll;
    CGPoint startPoint = [self screenPointForViewportPoint:CGPointMake(selection.start_x, startTop)];
    CGPoint endPoint = [self screenPointForViewportPoint:CGPointMake(selection.end_x, endTop)];
    CGFloat startHeight = selection.start_height * _zoom.scale;
    CGFloat endHeight = selection.end_height * _zoom.scale;
    ((W6SelectionHandle *)_startHandle).caretHeight = startHeight;
    ((W6SelectionHandle *)_endHandle).caretHeight = endHeight;
    _startHandle.frame = CGRectMake(startPoint.x - 22, startPoint.y - 14, 44, startHeight + 14);
    _endHandle.frame = CGRectMake(endPoint.x - 22, endPoint.y, 44, endHeight + 14);
    [_startHandle setNeedsDisplay];
    [_endHandle setNeedsDisplay];
    _startHandle.hidden = NO;
    _endHandle.hidden = NO;
    if (_selectionMenuWanted && !_panning && ![self flinging]) {
        _selectionMenuWanted = NO;
        // taking first responder from the page would close the editing keyboard
        if (![self isFirstResponder])
            [_menuTarget becomeFirstResponder];
        CGFloat top = MIN(startPoint.y, endPoint.y);
        CGRect target = CGRectMake(MIN(startPoint.x, endPoint.x), top, MAX(40, ABS(endPoint.x - startPoint.x)), 20);
        UIMenuController *menu = [UIMenuController sharedMenuController];
        _selectionTarget = target;
        // a system before ios 6 has no share sheet to hand the text to
        if (!_shareItem && NSClassFromString(@"UIActivityViewController"))
            _shareItem = [[UIMenuItem alloc] initWithTitle:W6T(@"Поделиться") action:@selector(shareSelection:)];
        menu.menuItems = _shareItem ? [NSArray arrayWithObject:_shareItem] : nil;
        [menu setTargetRect:target inView:self];
        [menu setMenuVisible:YES animated:YES];
    }
}

#pragma mark keyboard

- (BOOL)canBecomeFirstResponder {
    return YES;
}

- (BOOL)hasText {
    // backspace is only sent for a responder that claims to have text
    return YES;
}

// what the page takes of the composition ends here: the composed text is final, or the field forgets it
- (void)endComposition {
    [_marked release];
    _marked = nil;
    _markedCaretStart = 0;
    _markedCaretEnd = 0;
}

// a page that rests is looked at a few times in a second, the first letter after a while should not wait for that
- (void)typed {
    if ([_delegate respondsToSelector:@selector(pageViewTouched:)])
        [_delegate pageViewTouched:self];
}

- (void)insertText:(NSString *)text {
    if (!_core || ![text length])
        return;
    [self typed];
    // the final text of a composition replaces what was composed
    if ([_marked length]) {
        [self endComposition];
        websix_core_confirm_composition(_core, [text UTF8String]);
        return;
    }
    websix_core_insert_text(_core, [text UTF8String]);
}

- (void)deleteBackward {
    if (!_core)
        return;
    [self typed];
    if ([_marked length]) {
        // the keyboard shortens its composition itself with setMarkedText; if it asks for a backspace the last composed character goes
        NSString *shorter = [_marked substringToIndex:[_marked rangeOfComposedCharacterSequenceAtIndex:[_marked length] - 1].location];
        [self setMarkedText:shorter selectedRange:NSMakeRange([shorter length], 0)];
        return;
    }
    websix_core_delete_backward(_core);
}

#pragma mark input methods

// Japanese, Chinese and Korean keyboards compose text before it is final and need a text input to do it: with a plain key input
// the kana keys of the Japanese keyboard had nowhere to put the text and nothing could be typed
- (void)setMarkedText:(NSString *)text selectedRange:(NSRange)selected {
    [self typed];
    if (!text)
        text = @"";
    NSString *composed = [text copy];
    [_marked release];
    _marked = composed;
    NSInteger length = (NSInteger)[composed length];
    _markedCaretStart = MIN((NSInteger)selected.location, length);
    _markedCaretEnd = MIN((NSInteger)(selected.location + selected.length), length);
    if (!length) {
        [self endComposition];
        if (_core)
            websix_core_set_composition(_core, "", 0, 0);
        return;
    }
    if (_core)
        websix_core_set_composition(_core, [composed UTF8String], (int)_markedCaretStart, (int)_markedCaretEnd);
}

- (void)unmarkText {
    if (![_marked length])
        return;
    [self endComposition];
    if (_core)
        websix_core_confirm_composition(_core, NULL);
}

- (UITextRange *)markedTextRange {
    return [_marked length] ? [W6TextRange rangeFrom:0 to:(NSInteger)[_marked length]] : nil;
}

- (NSDictionary *)markedTextStyle { return nil; }
- (void)setMarkedTextStyle:(NSDictionary *)style { (void)style; }

- (UITextRange *)selectedTextRange {
    return [W6TextRange rangeFrom:_markedCaretStart to:_markedCaretEnd];
}
- (void)setSelectedTextRange:(UITextRange *)range {
    // the caret of the page is the page's: only a move inside a composition is kept
    if ([_marked length] && range) {
        _markedCaretStart = MIN(W6OffsetOf(range.start), (NSInteger)[_marked length]);
        _markedCaretEnd = MIN(W6OffsetOf(range.end), (NSInteger)[_marked length]);
    }
}

- (NSString *)textInRange:(UITextRange *)range {
    NSString *text = _marked ? _marked : @"";
    NSInteger start = MIN(W6OffsetOf(range.start), (NSInteger)[text length]);
    NSInteger end = MIN(W6OffsetOf(range.end), (NSInteger)[text length]);
    return end > start ? [text substringWithRange:NSMakeRange((NSUInteger)start, (NSUInteger)(end - start))] : @"";
}

- (void)replaceRange:(UITextRange *)range withText:(NSString *)text {
    (void)range;
    [self insertText:text];
}

- (UITextPosition *)beginningOfDocument { return [W6TextPosition positionAt:0]; }
- (UITextPosition *)endOfDocument { return [W6TextPosition positionAt:(NSInteger)[_marked length]]; }

- (UITextRange *)textRangeFromPosition:(UITextPosition *)from toPosition:(UITextPosition *)to {
    return [W6TextRange rangeFrom:W6OffsetOf(from) to:W6OffsetOf(to)];
}

- (UITextPosition *)positionFromPosition:(UITextPosition *)position offset:(NSInteger)offset {
    NSInteger moved = W6OffsetOf(position) + offset;
    if (moved < 0 || moved > (NSInteger)[_marked length])
        return nil;
    return [W6TextPosition positionAt:moved];
}

- (UITextPosition *)positionFromPosition:(UITextPosition *)position inDirection:(UITextLayoutDirection)direction offset:(NSInteger)offset {
    BOOL back = direction == UITextLayoutDirectionLeft || direction == UITextLayoutDirectionUp;
    return [self positionFromPosition:position offset:back ? -offset : offset];
}

- (NSComparisonResult)comparePosition:(UITextPosition *)position toPosition:(UITextPosition *)other {
    NSInteger a = W6OffsetOf(position), b = W6OffsetOf(other);
    return a < b ? NSOrderedAscending : (a > b ? NSOrderedDescending : NSOrderedSame);
}

- (NSInteger)offsetFromPosition:(UITextPosition *)from toPosition:(UITextPosition *)to {
    return W6OffsetOf(to) - W6OffsetOf(from);
}

- (id<UITextInputDelegate>)inputDelegate { return _inputDelegate; }
- (void)setInputDelegate:(id<UITextInputDelegate>)delegate { _inputDelegate = delegate; }

- (id<UITextInputTokenizer>)tokenizer {
    if (!_tokenizer)
        _tokenizer = [[UITextInputStringTokenizer alloc] initWithTextInput:self];
    return _tokenizer;
}

- (UITextPosition *)positionWithinRange:(UITextRange *)range farthestInDirection:(UITextLayoutDirection)direction {
    BOOL back = direction == UITextLayoutDirectionLeft || direction == UITextLayoutDirectionUp;
    return back ? range.start : range.end;
}

- (UITextRange *)characterRangeByExtendingPosition:(UITextPosition *)position inDirection:(UITextLayoutDirection)direction {
    NSInteger at = W6OffsetOf(position);
    BOOL back = direction == UITextLayoutDirectionLeft || direction == UITextLayoutDirectionUp;
    return back ? [W6TextRange rangeFrom:0 to:at] : [W6TextRange rangeFrom:at to:(NSInteger)[_marked length]];
}

- (UITextWritingDirection)baseWritingDirectionForPosition:(UITextPosition *)position inDirection:(UITextStorageDirection)direction {
    (void)position; (void)direction;
    return UITextWritingDirectionNatural;
}
- (void)setBaseWritingDirection:(UITextWritingDirection)direction forRange:(UITextRange *)range { (void)direction; (void)range; }

// the keyboard puts its candidate list at the caret: the page does not tell where its caret is, so the middle of the view stands for it
- (CGRect)firstRectForRange:(UITextRange *)range {
    (void)range;
    return CGRectMake(CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds), 2, 20);
}
- (CGRect)caretRectForPosition:(UITextPosition *)position {
    (void)position;
    return CGRectMake(CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds), 2, 20);
}
- (NSArray *)selectionRectsForRange:(UITextRange *)range { (void)range; return [NSArray array]; }
- (UITextPosition *)closestPositionToPoint:(CGPoint)point { (void)point; return [self endOfDocument]; }
- (UITextPosition *)closestPositionToPoint:(CGPoint)point withinRange:(UITextRange *)range { (void)point; return range.end; }
- (UITextRange *)characterRangeAtPoint:(CGPoint)point { (void)point; return [W6TextRange rangeFrom:0 to:(NSInteger)[_marked length]]; }

// no spell check of the system either: it would compose English words behind the page's back
- (UITextSpellCheckingType)spellCheckingType { return UITextSpellCheckingTypeNo; }

- (UIKeyboardType)keyboardType {
    switch (_inputKind) {
    case WEBSIX_INPUT_URL: return UIKeyboardTypeURL;
    case WEBSIX_INPUT_EMAIL: return UIKeyboardTypeEmailAddress;
    case WEBSIX_INPUT_NUMBER: return UIKeyboardTypeNumbersAndPunctuation;
    default: return UIKeyboardTypeDefault;
    }
}

- (UIReturnKeyType)returnKeyType {
    switch (_inputKind) {
    case WEBSIX_INPUT_MULTILINE: return UIReturnKeyDefault;
    case WEBSIX_INPUT_SEARCH: return UIReturnKeySearch;
    default: return UIReturnKeyGo;
    }
}

- (BOOL)isSecureTextEntry {
    return _inputKind == WEBSIX_INPUT_PASSWORD;
}

- (UITextAutocorrectionType)autocorrectionType {
    // there is no text context to correct against, the keyboard would only guess from single letters
    return UITextAutocorrectionTypeNo;
}

- (UITextAutocapitalizationType)autocapitalizationType {
    return UITextAutocapitalizationTypeNone;
}

@end
