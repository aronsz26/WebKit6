#import "W6SceneView.h"
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <dlfcn.h>

typedef struct {
    CFTypeID (*type)(void);
    int (*lock)(CFTypeRef, uint32_t, uint32_t *);
    int (*unlock)(CFTypeRef, uint32_t, uint32_t *);
    void *(*base)(CFTypeRef);
    size_t (*rowBytes)(CFTypeRef);
    size_t (*width)(CFTypeRef);
    size_t (*height)(CFTypeRef);
} W6SurfaceCalls;

// the surfaces among the contents of the layers that touch the picture, each with its layer
static void W6CollectSurfaces(CALayer *layer, CALayer *root, CGRect area, CFTypeID type, NSMutableArray *found) {
    if (layer.hidden)
        return;
    id contents = layer.contents;
    if (contents && CFGetTypeID((CFTypeRef)contents) == type && CGRectIntersectsRect([layer convertRect:layer.bounds toLayer:root], area))
        [found addObject:layer];
    for (CALayer *child in layer.sublayers)
        W6CollectSurfaces(child, root, area, type, found);
}

static W6SurfaceCalls calls;
static BOOL usable;
static void W6LookForSurfaces(void) {
    static BOOL looked;
    if (!looked) {
        looked = YES;
        void *library = dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_LAZY);
        if (library) {
            *(void **)&calls.type = dlsym(library, "IOSurfaceGetTypeID");
            *(void **)&calls.lock = dlsym(library, "IOSurfaceLock");
            *(void **)&calls.unlock = dlsym(library, "IOSurfaceUnlock");
            *(void **)&calls.base = dlsym(library, "IOSurfaceGetBaseAddress");
            *(void **)&calls.rowBytes = dlsym(library, "IOSurfaceGetBytesPerRow");
            *(void **)&calls.width = dlsym(library, "IOSurfaceGetWidth");
            *(void **)&calls.height = dlsym(library, "IOSurfaceGetHeight");
            usable = calls.type && calls.lock && calls.unlock && calls.base && calls.rowBytes && calls.width && calls.height;
        }
    }
}

// the part of a surface that a tile of this size fills
static CGRect W6SurfacePart(CFTypeRef surface, unsigned width, unsigned height) {
    W6LookForSurfaces();
    size_t across = usable ? calls.width(surface) : 0, down = usable ? calls.height(surface) : 0;
    return across && down ? CGRectMake(0, 0, MIN(1, (CGFloat)width / across), MIN(1, (CGFloat)height / down)) : CGRectMake(0, 0, 1, 1);
}

void W6RenderLayer(CALayer *layer, CGContextRef context) {
    W6LookForSurfaces();
    NSMutableArray *layers = [NSMutableArray array];
    if (usable)
        W6CollectSurfaces(layer, layer, layer.bounds, calls.type(), layers);
    // an image over the same memory stands in for each surface while the picture is drawn. nothing of it reaches the screen: the surfaces are
    // back before the transaction ends
    NSMutableArray *surfaces = [NSMutableArray arrayWithCapacity:[layers count]];
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    for (CALayer *picture in layers) {
        id surface = picture.contents;
        [surfaces addObject:surface];
        CFTypeRef held = (CFTypeRef)surface;
        static const uint32_t readOnly = 1;
        if (calls.lock(held, readOnly, NULL))
            continue;
        size_t row = calls.rowBytes(held), width = calls.width(held), height = calls.height(held);
        CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, calls.base(held), row * height, NULL);
        CGImageRef image = provider ? CGImageCreate(width, height, 8, 32, row, space,
            kCGBitmapByteOrder32Little | (picture.opaque ? kCGImageAlphaNoneSkipFirst : kCGImageAlphaPremultipliedFirst), provider, NULL, NO, kCGRenderingIntentDefault) : NULL;
        CGDataProviderRelease(provider);
        if (image)
            picture.contents = (id)image;
        else
            calls.unlock(held, readOnly, NULL);
        CGImageRelease(image);
    }
    [layer renderInContext:context];
    for (NSUInteger i = 0; i < [layers count]; ++i) {
        CALayer *picture = [layers objectAtIndex:i];
        id surface = [surfaces objectAtIndex:i];
        if (picture.contents == surface)
            continue;
        picture.contents = surface;
        calls.unlock((CFTypeRef)surface, 1, NULL);
    }
    [CATransaction commit];
    CGColorSpaceRelease(space);
}

@interface W6SceneNode : NSObject {
@public
    CALayer *layer;
    CALayer *contents;
    CALayer *children;
    CALayer *canvas;
    NSMutableDictionary *tiles;
    NSMutableDictionary *pixels;
    uint32_t background;
    BOOL hasBackground;
    BOOL animated;
    /* a player hangs in it, or it cuts another one: it stays even with nothing of its own */
    BOOL needed;
    BOOL empty;
    /* what is in contents is not shown, also when it comes later */
    BOOL covered;
    /* the shape of corners that are not all alike, cornerRadius takes only one number before ios 11 */
    CAShapeLayer *shape;
    CGRect shapeRect;
    float corners[4];
}
- (id)initWithPreserves3D:(BOOL)preserves;
- (CALayer *)contents;
- (CALayer *)children;
@end

@implementation W6SceneNode
- (id)initWithPreserves3D:(BOOL)preserves {
    self = [super init];
    if (!self)
        return nil;
    layer = preserves ? [[CATransformLayer alloc] init] : [[CALayer alloc] init];
    tiles = [[NSMutableDictionary alloc] init];
    pixels = [[NSMutableDictionary alloc] init];
    return self;
}
// most boxes of a page have no pixels of their own or nothing in them. the system goes through every layer with each frame, on or off the screen, so
// the two come when something goes into them: heise.de had 374 layers where the engine of the system has 68
- (CALayer *)contents {
    if (!contents) {
        contents = [[CALayer alloc] init];
        contents.anchorPoint = CGPointZero;
        contents.hidden = covered;
        [layer insertSublayer:contents atIndex:0];
    }
    return contents;
}
- (CALayer *)children {
    if (!children) {
        children = [[CALayer alloc] init];
        children.anchorPoint = CGPointZero;
        [layer addSublayer:children];
    }
    return children;
}
- (void)dealloc {
    [layer removeFromSuperlayer];
    [layer release];
    [contents release];
    [children release];
    [canvas removeFromSuperlayer];
    [canvas release];
    [shape release];
    [tiles release];
    [pixels release];
    [super dealloc];
}
@end

static CGPathRef W6SceneCreateCorners(CGRect box, const float *radius) {
    CGMutablePathRef path = CGPathCreateMutable();
    CGFloat most = MIN(box.size.width, box.size.height) / 2, r[4];
    for (int i = 0; i < 4; ++i)
        r[i] = MIN(radius[i], most);
    CGFloat left = CGRectGetMinX(box), right = CGRectGetMaxX(box), top = CGRectGetMinY(box), bottom = CGRectGetMaxY(box);
    CGPathMoveToPoint(path, NULL, left + r[0], top);
    CGPathAddArcToPoint(path, NULL, right, top, right, bottom, r[1]);
    CGPathAddArcToPoint(path, NULL, right, bottom, left, bottom, r[2]);
    CGPathAddArcToPoint(path, NULL, left, bottom, left, top, r[3]);
    CGPathAddArcToPoint(path, NULL, left, top, right, top, r[0]);
    CGPathCloseSubpath(path);
    return path;
}

static CATransform3D W6SceneTransform(const double *values) {
    CATransform3D result;
    result.m11 = values[0]; result.m12 = values[1]; result.m13 = values[2]; result.m14 = values[3];
    result.m21 = values[4]; result.m22 = values[5]; result.m23 = values[6]; result.m24 = values[7];
    result.m31 = values[8]; result.m32 = values[9]; result.m33 = values[10]; result.m34 = values[11];
    result.m41 = values[12]; result.m42 = values[13]; result.m43 = values[14]; result.m44 = values[15];
    return result;
}

static void W6SceneReleasePixels(void *context, const void *data, size_t size) {
    (void)data;
    (void)size;
    websix_image_release(context);
}

@implementation W6SceneView
- (id)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    self.userInteractionEnabled = NO;
    self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.backgroundColor = [UIColor clearColor];
    self.opaque = NO;
    _nodes = [[NSMutableDictionary alloc] init];
    return self;
}

- (void)dealloc {
    [self clearScene];
    [_nodes release];
    [super dealloc];
}

- (void)clearScene {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    for (W6SceneNode *node in [_nodes allValues])
        [node->layer removeFromSuperlayer];
    [_nodes removeAllObjects];
    [CATransaction commit];
    free(_row);
    _row = NULL;
    free(_up);
    _up = NULL;
    websix_scene_release(_scene);
    _scene = NULL;
}

// grey boxes that shimmer until the page has its content: willhaben.at shows 81, and the graphics chip of an iphone 4S fell to
// 20 frames per second. a spinner or two go on
static BOOL W6SceneRestsEndless(const websix_scene_layer *states, unsigned count) {
#ifdef __arm__
    unsigned endless = 0;
    for (unsigned i = 0; i < count; ++i)
        for (unsigned j = 0; j < states[i].animation_count; ++j)
            if (states[i].animations[j].iterations < 0 && ++endless > 12)
                return YES;
#else
    (void)states;
    (void)count;
#endif
    return NO;
}

// everything of a layer but its place, which the scroll of the moment moves: most layers of a page stay as they are from one scene to the next,
// and going through each of them took more of the interface than showing the new tiles
static BOOL W6SceneSteady(const websix_scene_layer *was, const websix_scene_layer *now) {
    if (was->canvas || now->canvas || was->animation_count || now->animation_count || was->tile_count != now->tile_count
        || was->width != now->width || was->height != now->height
        || memcmp(&was->anchor_x, &now->anchor_x, offsetof(websix_scene_layer, bounds_y) + sizeof was->bounds_y - offsetof(websix_scene_layer, anchor_x))
        || memcmp(was->transform, now->transform, offsetof(websix_scene_layer, viewport_clip) - offsetof(websix_scene_layer, transform)))
        return NO;
    for (unsigned i = 0; i < now->tile_count; ++i) {
        const websix_scene_tile *a = &was->tiles[i], *b = &now->tiles[i];
        if (a->serial != b->serial || a->x != b->x || a->y != b->y || a->scale != b->scale || a->width != b->width || a->height != b->height)
            return NO;
    }
    return YES;
}

// a branch with nothing to see in it is left out whole
- (void)hideEmpty:(const websix_scene_layer *)states count:(unsigned)count row:(void **)row same:(BOOL)same {
    if (!same) {
        free(_up);
        _up = malloc((count ? count : 1) * sizeof *_up);
        for (unsigned i = 0; _up && i < count; ++i) {
            // a parent comes before what is in it, mostly right before
            int up = (int)i - 1;
            while (up >= 0 && states[up].id != states[i].parent)
                --up;
            _up[i] = up < 0 && states[i].parent ? -2 : up;
        }
    }
    unsigned char *full = _up ? calloc(count ? count : 1, 1) : NULL;
    if (!full)
        return;
    // one whose parent does not come before it: nothing is known about any of them, so all stay
    for (unsigned i = 0; i < count; ++i) {
        if (_up[i] == -2) {
            memset(full, 1, count);
            break;
        }
    }
    for (unsigned i = count; i-- > 0;) {
        const websix_scene_layer *state = &states[i];
        W6SceneNode *node = (W6SceneNode *)row[i];
        if (state->tile_count || state->canvas || state->background >> 24 || state->mask || node->needed)
            full[i] = 1;
        if (full[i] && _up[i] >= 0)
            full[_up[i]] = 1;
        if (node->empty == full[i]) {
            node->empty = !full[i];
            node->layer.hidden = node->empty;
        }
    }
    free(full);
}

- (void)showScene:(websix_scene *)scene {
    _placed = NO;
    static CGColorSpaceRef space;
    if (!space)
        space = CGColorSpaceCreateDeviceRGB();
    if (!scene || *websix_scene_error(scene))
        return;
    if (websix_scene_tile_size() != sizeof(websix_scene_tile)) {
        NSLog(@"webkit6: renderer and app disagree on scene tile layout");
        return;
    }
    websix_scene_retain(scene);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    NSMutableSet *present = [NSMutableSet set];
    const websix_scene_layer *states = websix_scene_layers(scene);
    unsigned count = websix_scene_layer_count(scene);
    // the same tree as the last scene: its nodes are known and stand where they belong
    const websix_scene_layer *before = _row && _rowScale == self.contentScaleFactor && websix_scene_layer_count(_scene) == count ? websix_scene_layers(_scene) : NULL;
    for (unsigned i = 0; before && i < count; ++i) {
        if (before[i].id != states[i].id || before[i].parent != states[i].parent || before[i].mask != states[i].mask || before[i].preserves_3d != states[i].preserves_3d)
            before = NULL;
    }
    BOOL arrange = !before;
    void **row = before ? _row : malloc((count ? count : 1) * sizeof *row);
    NSMutableDictionary *orders = [NSMutableDictionary dictionary];
    BOOL rest = W6SceneRestsEndless(states, count);
    for (unsigned i = 0; i < count; ++i) {
        const websix_scene_layer *state = &states[i];
        if (before && W6SceneSteady(&before[i], state)) {
            CALayer *still = ((W6SceneNode *)_row[i])->layer;
            CGPoint place = CGPointMake(state->x + state->anchor_x * state->width, state->y + state->anchor_y * state->height);
            if (!CGPointEqualToPoint(still.position, place))
                still.position = place;
            continue;
        }
        NSNumber *key = before ? nil : [NSNumber numberWithUnsignedLongLong:state->id];
        if (key)
            [present addObject:key];
        W6SceneNode *node = before ? (W6SceneNode *)_row[i] : [_nodes objectForKey:key];
        // corners of its own shape hang on a mask that is put in place below
        if (before && (node->shape || state->clip_radius[0] != state->clip_radius[1] || state->clip_radius[1] != state->clip_radius[2] || state->clip_radius[2] != state->clip_radius[3]))
            arrange = YES;
        if (node && [node->layer isKindOfClass:[CATransformLayer class]] != !!state->preserves_3d) {
            [_nodes removeObjectForKey:key];
            node = nil;
        }
        if (!node) {
            node = [[[W6SceneNode alloc] initWithPreserves3D:state->preserves_3d] autorelease];
            [_nodes setObject:node forKey:key];
        }
        if (row)
            row[i] = node;
        CALayer *layer = node->layer;
        CGFloat screenScale = self.contentScaleFactor;
        // a transform layer has no pixels and takes neither of the two: Core Animation says so in the log each time, and fifty of those lines
        // held the interface for 80 ms on an iphone 4S when heise.de came in
        BOOL drawn = !state->preserves_3d;
        if (drawn && layer.contentsScale != screenScale)
            layer.contentsScale = screenScale;
        if (state->tile_count || state->canvas)
            [node contents];
        CGPoint anchor = CGPointMake(state->anchor_x, state->anchor_y);
        CGRect bounds = CGRectMake(state->bounds_x, state->bounds_y, state->width, state->height);
        CGPoint position = CGPointMake(state->x + state->anchor_x * state->width, state->y + state->anchor_y * state->height);
        CATransform3D transform = W6SceneTransform(state->transform);
        CATransform3D childrenTransform = W6SceneTransform(state->children_transform);
        if (!CGPointEqualToPoint(layer.anchorPoint, anchor))
            layer.anchorPoint = anchor;
        if (layer.anchorPointZ != state->anchor_z)
            layer.anchorPointZ = state->anchor_z;
        if (!CGRectEqualToRect(layer.bounds, bounds))
            layer.bounds = bounds;
        if (!CGPointEqualToPoint(layer.position, position))
            layer.position = position;
        if (!CATransform3DEqualToTransform(layer.transform, transform))
            layer.transform = transform;
        if (layer.opacity != state->opacity)
            layer.opacity = state->opacity;
        if (layer.doubleSided != !!state->backface_visible)
            layer.doubleSided = state->backface_visible;
        if (layer.masksToBounds != !!state->clips)
            layer.masksToBounds = state->clips;
        const float *cut = state->clip_radius;
        BOOL alike = cut[0] == cut[1] && cut[1] == cut[2] && cut[2] == cut[3];
        CGFloat radius = state->clips && alike && drawn ? MIN(cut[0], MIN(state->width, state->height) / 2) : 0;
        if (layer.cornerRadius != radius)
            layer.cornerRadius = radius;
        if (!state->clips || alike || !drawn) {
            [node->shape release];
            node->shape = nil;
        } else if (!node->shape || !CGRectEqualToRect(node->shapeRect, bounds) || memcmp(node->corners, cut, sizeof node->corners)) {
            if (!node->shape)
                node->shape = [[CAShapeLayer alloc] init];
            CGPathRef path = W6SceneCreateCorners(bounds, cut);
            node->shape.path = path;
            CGPathRelease(path);
            node->shapeRect = bounds;
            memcpy(node->corners, cut, sizeof node->corners);
        }
        if (node->covered != !!state->hidden) {
            node->covered = !!state->hidden;
            node->contents.hidden = node->covered;
        }
        if (node->children || !CATransform3DIsIdentity(childrenTransform)) {
            CALayer *children = [node children];
            if (!CATransform3DEqualToTransform(children.sublayerTransform, childrenTransform))
                children.sublayerTransform = childrenTransform;
        }
        if (drawn && (!node->hasBackground || node->background != state->background)) {
            uint32_t color = state->background;
            layer.backgroundColor = [UIColor colorWithRed:((color >> 16) & 255) / 255.0f
                                                    green:((color >> 8) & 255) / 255.0f
                                                     blue:(color & 255) / 255.0f alpha:(color >> 24) / 255.0f].CGColor;
            node->background = color;
            node->hasBackground = YES;
        }
        NSMutableSet *animationKeys = state->animation_count ? [NSMutableSet set] : nil;
        for (unsigned j = 0; j < state->animation_count; ++j) {
            const websix_scene_animation *source = &state->animations[j];
            if (rest && source->iterations < 0)
                continue;
            NSString *animationKey = [NSString stringWithFormat:@"w6:%llu", (unsigned long long)source->id];
            [animationKeys addObject:animationKey];
            if ([layer animationForKey:animationKey])
                continue;
            CAKeyframeAnimation *animation = [CAKeyframeAnimation animationWithKeyPath:source->property == 1 ? @"opacity" : @"transform"];
            NSMutableArray *values = [NSMutableArray array];
            NSMutableArray *times = [NSMutableArray array];
            NSMutableArray *timing = [NSMutableArray array];
            for (unsigned k = 0; k < source->count; ++k) {
                const websix_scene_keyframe *frame = &source->frames[k];
                [times addObject:[NSNumber numberWithDouble:frame->time]];
                if (source->property == 1)
                    [values addObject:[NSNumber numberWithDouble:frame->values[0]]];
                else
                    [values addObject:[NSValue valueWithCATransform3D:W6SceneTransform(frame->values)]];
                if (k + 1 < source->count)
                    [timing addObject:[CAMediaTimingFunction functionWithControlPoints:frame->bezier[0] :frame->bezier[1] :frame->bezier[2] :frame->bezier[3]]];
            }
            animation.values = values;
            animation.keyTimes = times;
            animation.timingFunctions = timing;
            animation.duration = source->duration;
            animation.autoreverses = source->alternate;
            animation.repeatCount = source->iterations < 0 ? HUGE_VALF : source->iterations / (source->alternate ? 2 : 1);
            animation.removedOnCompletion = !(source->fill & 1);
            if (source->fill == 3)
                animation.fillMode = kCAFillModeBoth;
            else if (source->fill == 2)
                animation.fillMode = kCAFillModeBackwards;
            else if (source->fill == 1)
                animation.fillMode = kCAFillModeForwards;
            animation.beginTime = [layer convertTime:CACurrentMediaTime() fromLayer:nil] - source->elapsed;
            if (source->paused) {
                animation.speed = 0;
                animation.beginTime = 0;
                animation.timeOffset = source->elapsed;
            }
            [layer addAnimation:animation forKey:animationKey];
        }
        // asking a layer for its keys makes an array each time, only a layer that was given one can have any
        if (node->animated || state->animation_count) {
            for (NSString *key in [layer animationKeys]) {
                if ([key hasPrefix:@"w6:"] && ![animationKeys containsObject:key])
                    [layer removeAnimationForKey:key];
            }
            node->animated = state->animation_count != 0;
        }
        NSMutableSet *tileKeys = state->tile_count ? [NSMutableSet set] : nil;
        for (unsigned j = 0; j < state->tile_count; ++j) {
            const websix_scene_tile *tile = &state->tiles[j];
            // one number per tile place, a string per tile per frame cost main thread time while the page
            // scrolled
            NSNumber *tileKey = [NSNumber numberWithLongLong:(long long)lroundf(tile->x) * 4294967296LL + (long long)(unsigned int)(int)lroundf(tile->y)];
            [tileKeys addObject:tileKey];
            NSNumber *previous = [node->pixels objectForKey:tileKey];
            CALayer *picture = [node->tiles objectForKey:tileKey];
            if (picture) {
                CGPoint position = CGPointMake(tile->x, tile->y);
                CGRect bounds = CGRectMake(0, 0, tile->width / tile->scale, tile->height / tile->scale);
                if (!CGPointEqualToPoint(picture.position, position))
                    picture.position = position;
                if (!CGRectEqualToRect(picture.bounds, bounds))
                    picture.bounds = bounds;
                if (picture.contentsScale != tile->scale)
                    picture.contentsScale = tile->scale;
                if (previous && [previous unsignedLongLongValue] == tile->serial)
                    continue;
            }
            // unchanged tiles keep only their own pixels alive while other layers animate
            CGImageRef image = NULL;
            if (!tile->surface) {
                websix_image_retain(tile->image);
                CGDataProviderRef provider = CGDataProviderCreateWithData(tile->image, tile->pixels, tile->row_bytes * tile->height, W6SceneReleasePixels);
                if (!provider) {
                    websix_image_release(tile->image);
                    NSLog(@"webkit6: cannot allocate scene image provider");
                    continue;
                }
                image = CGImageCreate(tile->width, tile->height, 8, 32, tile->row_bytes, space,
                    kCGBitmapByteOrder32Little | (tile->opaque ? kCGImageAlphaNoneSkipFirst : kCGImageAlphaPremultipliedFirst), provider, NULL, NO, kCGRenderingIntentDefault);
                CGDataProviderRelease(provider);
                if (!image) {
                    NSLog(@"webkit6: cannot allocate scene image");
                    continue;
                }
            }
            if (!picture) {
                picture = [CALayer layer];
                picture.anchorPoint = CGPointZero;
                [node->contents addSublayer:picture];
                [node->tiles setObject:picture forKey:tileKey];
            }
            picture.position = CGPointMake(tile->x, tile->y);
            picture.bounds = CGRectMake(0, 0, tile->width / tile->scale, tile->height / tile->scale);
            picture.contentsScale = tile->scale;
            // the compositor of a slow phone copies such a tile and does not mix it with what lies under it
            if (picture.opaque != !!tile->opaque)
                picture.opaque = !!tile->opaque;
            CGRect part = tile->surface ? W6SurfacePart((CFTypeRef)tile->surface, tile->width, tile->height) : CGRectMake(0, 0, 1, 1);
            if (!CGRectEqualToRect(picture.contentsRect, part))
                picture.contentsRect = part;
            picture.contents = tile->surface ? (id)tile->surface : (id)image;
            [node->pixels setObject:[NSNumber numberWithUnsignedLongLong:tile->serial] forKey:tileKey];
            if (image)
                CGImageRelease(image);
        }
        // every key of this scene is in the node by now, unless an image failed: the same number means the same tiles
        NSArray *held = [node->tiles count] == [tileKeys count] ? nil : [node->tiles allKeys];
        for (NSNumber *tileKey in held) {
            if (![tileKeys containsObject:tileKey]) {
                [[node->tiles objectForKey:tileKey] removeFromSuperlayer];
                [node->tiles removeObjectForKey:tileKey];
                [node->pixels removeObjectForKey:tileKey];
            }
        }
        // a WebGL canvas: the layer that the context presents its frames into. its bounds are the pixels of the
        // canvas and belong to the context, so it is placed and scaled by position and transform only
        websix_canvas *surface = state->canvas;
        CALayer *canvasLayer = surface && surface->layer && surface->width && surface->height ? (CALayer *)surface->layer : nil;
        if (canvasLayer != node->canvas) {
            [node->canvas removeFromSuperlayer];
            [node->canvas release];
            node->canvas = [canvasLayer retain];
        }
        if (canvasLayer) {
            CGPoint position = CGPointMake(state->canvas_x, state->canvas_y);
            CATransform3D scale = CATransform3DMakeScale(state->canvas_width / surface->width, state->canvas_height / surface->height, 1);
            if (!CGPointEqualToPoint(canvasLayer.position, position))
                canvasLayer.position = position;
            if (!CATransform3DEqualToTransform(canvasLayer.transform, scale))
                canvasLayer.transform = scale;
            CGFloat corner = !state->clips && alike && scale.m11 > 0 ? MIN(cut[0] / scale.m11, MIN(surface->width, surface->height) / 2.0f) : 0;
            if (canvasLayer.cornerRadius != corner) {
                canvasLayer.cornerRadius = corner;
                canvasLayer.masksToBounds = corner > 0;
            }
            // tiles that come later are added over it, so it is put last again whenever it is not
            if (canvasLayer.superlayer != node->contents || [node->contents.sublayers lastObject] != canvasLayer)
                [node->contents addSublayer:canvasLayer];
        }
    }
    for (NSNumber *key in before ? nil : [_nodes allKeys]) {
        if (![present containsObject:key])
            [_nodes removeObjectForKey:key];
    }
    for (unsigned i = 0; arrange && i < count; ++i) {
        const websix_scene_layer *state = &states[i];
        W6SceneNode *node = [_nodes objectForKey:[NSNumber numberWithUnsignedLongLong:state->id]];
        W6SceneNode *parent = [_nodes objectForKey:[NSNumber numberWithUnsignedLongLong:state->parent]];
        if (!parent || parent->layer.mask != node->layer) {
            CALayer *host = parent ? [parent children] : self.layer;
            NSNumber *parentKey = [NSNumber numberWithUnsignedLongLong:state->parent];
            NSUInteger index = [[orders objectForKey:parentKey] unsignedIntegerValue];
            NSArray *siblings = host.sublayers;
            // scrolling changes geometry, it does not need to reparent an unchanged tree
            if (node->layer.superlayer != host || index >= [siblings count] || [siblings objectAtIndex:index] != node->layer)
                [host insertSublayer:node->layer atIndex:(unsigned)index];
            [orders setObject:[NSNumber numberWithUnsignedInteger:index + 1] forKey:parentKey];
        }
        W6SceneNode *mask = [_nodes objectForKey:[NSNumber numberWithUnsignedLongLong:state->mask]];
        CALayer *maskLayer = mask ? mask->layer : node->shape;
        if (mask)
            mask->needed = YES;
        if (node->layer.mask != maskLayer) {
            [maskLayer removeFromSuperlayer];
            node->layer.mask = maskLayer;
        }
    }
    if (row)
        [self hideEmpty:states count:count row:row same:before != NULL];
    [CATransaction commit];
    if (!before) {
        free(_row);
        _row = row;
        _rowScale = self.contentScaleFactor;
    }
    websix_scene_release(_scene);
    _scene = scene;
}

- (CALayer *)contentsLayerForLayerID:(uint64_t)identifier {
    if (!identifier)
        return nil;
    W6SceneNode *node = [_nodes objectForKey:[NSNumber numberWithUnsignedLongLong:identifier]];
    if (!node)
        return nil;
    if (!node->needed) {
        node->needed = YES;
        for (W6SceneNode *up = node; up; ) {
            if (up->empty) {
                up->empty = NO;
                up->layer.hidden = NO;
            }
            CALayer *host = up->layer.superlayer;
            up = nil;
            for (W6SceneNode *other in host ? [_nodes allValues] : nil) {
                if (other->children == host) {
                    up = other;
                    break;
                }
            }
        }
    }
    return [node contents];
}

- (void)scrollWithCore:(websix_core *)core {
    if (!_scene)
        return;
    websix_scroll_state scroll;
    websix_core_read_scroll_state(core, &scroll);
    // a page that stands still has its layers in place
    if (_placed && !memcmp(&scroll, &_scroll, sizeof scroll))
        return;
    _scroll = scroll;
    _placed = YES;
    CGFloat delta = scroll.root_y - websix_scene_scroll_y(_scene);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    const websix_scene_layer *states = websix_scene_layers(_scene);
    for (unsigned i = 0; i < websix_scene_layer_count(_scene); ++i) {
        const websix_scene_layer *state = &states[i];
        if (!state->scroll_id && !state->fixed && !state->sticky.scroll_id)
            continue;
        W6SceneNode *node = _row ? (W6SceneNode *)_row[i] : [_nodes objectForKey:[NSNumber numberWithUnsignedLongLong:state->id]];
        CGFloat dx = 0, dy = state->fixed ? delta : 0;
        int x, y;
        if (state->scroll_id && websix_scroll_state_offset(&scroll, state->scroll_id, &x, &y)) {
            dx -= x - state->scroll_x;
            dy -= y - state->scroll_y;
        }
        if (state->sticky.scroll_id && websix_scroll_state_offset(&scroll, state->sticky.scroll_id, &x, &y)) {
            float stickyX, stickyY;
            websix_sticky_delta(&state->sticky, x - state->sticky.scroll_x, y - state->sticky.scroll_y, &stickyX, &stickyY);
            dx += stickyX;
            dy += stickyY;
        }
        CGPoint position = CGPointMake(state->x + state->anchor_x * state->width + dx, state->y + state->anchor_y * state->height + dy);
        if (!CGPointEqualToPoint(node->layer.position, position))
            node->layer.position = position;
    }
    [CATransaction commit];
}
@end
