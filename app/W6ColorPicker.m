#import "W6ColorPicker.h"
#import "W6Compat.h"
#import "W6Theme.h"
#include "websix_color.h"
#import <QuartzCore/QuartzCore.h>

static const CGFloat W6TrackHeight = 28;
static const CGFloat W6CardHeight = 76;
static const CGFloat W6ColorMargin = 20;

static UIColor *W6ColorFrom(float hue, float saturation, float value) {
    uint8_t rgb[3];
    websix_color_hsv_to_rgb(hue, saturation, value, rgb);
    return [UIColor colorWithRed:rgb[0] / 255.0f green:rgb[1] / 255.0f blue:rgb[2] / 255.0f alpha:1];
}

// a pill with a gradient in it and a round handle that follows the finger
@interface W6ColorTrack : UIControl {
    CAGradientLayer *_gradient;
    UIView *_handle;
    float _fraction;
}
@property(nonatomic, assign) float fraction;
- (void)setStops:(NSArray *)colors;
- (void)setHandleColor:(UIColor *)color;
@end

@implementation W6ColorTrack
@synthesize fraction = _fraction;

- (id)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    self.backgroundColor = [UIColor clearColor];
    _gradient = [[CAGradientLayer layer] retain];
    _gradient.startPoint = CGPointMake(0, 0.5f);
    _gradient.endPoint = CGPointMake(1, 0.5f);
    _gradient.cornerRadius = W6TrackHeight / 2;
    [self.layer addSublayer:_gradient];
    _handle = [[UIView alloc] initWithFrame:CGRectMake(0, 0, W6TrackHeight + 4, W6TrackHeight + 4)];
    _handle.layer.cornerRadius = (W6TrackHeight + 4) / 2;
    _handle.layer.borderWidth = 3;
    _handle.layer.borderColor = [[UIColor whiteColor] CGColor];
    _handle.layer.shadowColor = [[UIColor blackColor] CGColor];
    _handle.layer.shadowOpacity = 0.35f;
    _handle.layer.shadowRadius = 2;
    _handle.layer.shadowOffset = CGSizeMake(0, 1);
    _handle.userInteractionEnabled = NO;
    [self addSubview:_handle];
    return self;
}

- (void)dealloc {
    [_gradient release];
    [_handle release];
    [super dealloc];
}

- (void)setStops:(NSArray *)colors {
    NSMutableArray *cg = [NSMutableArray array];
    for (UIColor *color in colors)
        [cg addObject:(id)[color CGColor]];
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _gradient.colors = cg;
    [CATransaction commit];
}

- (void)setHandleColor:(UIColor *)color { _handle.backgroundColor = color; }

- (void)setFraction:(float)fraction {
    _fraction = fraction < 0 ? 0 : (fraction > 1 ? 1 : fraction);
    [self setNeedsLayout];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat width = self.bounds.size.width, height = self.bounds.size.height;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _gradient.frame = CGRectMake(0, (height - W6TrackHeight) / 2, width, W6TrackHeight);
    [CATransaction commit];
    // the handle stays inside the pill at both ends
    CGFloat travel = MAX((CGFloat)0, width - W6TrackHeight);
    _handle.center = CGPointMake(W6TrackHeight / 2 + travel * _fraction, height / 2);
}

- (BOOL)moveTo:(UITouch *)touch {
    CGFloat travel = MAX((CGFloat)1, self.bounds.size.width - W6TrackHeight);
    CGFloat x = [touch locationInView:self].x - W6TrackHeight / 2;
    self.fraction = (float)(x / travel);
    [self sendActionsForControlEvents:UIControlEventValueChanged];
    return YES;
}

- (BOOL)beginTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event { (void)event; return [self moveTo:touch]; }
- (BOOL)continueTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event { (void)event; return [self moveTo:touch]; }
@end

@implementation W6ColorPicker

+ (CGFloat)preferredHeight { return W6ColorMargin + W6CardHeight + 3 * (W6TrackHeight + 20) + 8; }

- (id)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    _card = [[UIView alloc] initWithFrame:CGRectZero];
    _card.layer.cornerRadius = [W6Theme isClassic] ? 10 : 24;
    [self addSubview:_card];
    _hex = [[UILabel alloc] initWithFrame:CGRectZero];
    _hex.font = [W6Theme boldSystemFontOfSize:22];
    _hex.textAlignment = W6TextAlignmentCenter;
    _hex.backgroundColor = [UIColor clearColor];
    [_card addSubview:_hex];
    NSMutableArray *tracks = [NSMutableArray array];
    for (int i = 0; i < 3; ++i) {
        W6ColorTrack *track = [[[W6ColorTrack alloc] initWithFrame:CGRectZero] autorelease];
        [track addTarget:self action:@selector(trackMoved:) forControlEvents:UIControlEventValueChanged];
        [self addSubview:track];
        [tracks addObject:track];
    }
    _tracks = [tracks retain];
    _saturation = 1;
    _value = 1;
    [self refresh];
    return self;
}

- (void)dealloc {
    [_card release];
    [_hex release];
    [_tracks release];
    [super dealloc];
}

- (NSString *)hex {
    uint8_t rgb[3];
    char text[8];
    websix_color_hsv_to_rgb(_hue, _saturation, _value, rgb);
    websix_color_format_hex(rgb, text);
    return [NSString stringWithUTF8String:text];
}

- (void)setHex:(NSString *)hex {
    uint8_t rgb[3];
    if (!websix_color_parse_hex([hex UTF8String], [hex length], rgb))
        return;
    websix_color_rgb_to_hsv(rgb, &_hue, &_saturation, &_value);
    [self refresh];
}

- (void)trackMoved:(W6ColorTrack *)track {
    NSUInteger index = [_tracks indexOfObject:track];
    if (index == 0)
        _hue = track.fraction * 360;
    else if (index == 1)
        _saturation = track.fraction;
    else
        _value = track.fraction;
    [self refresh];
    [self sendActionsForControlEvents:UIControlEventValueChanged];
}

// the card, the digits and the tracks show the color. a track draws what its value would give with the other two as they are
- (void)refresh {
    UIColor *color = W6ColorFrom(_hue, _saturation, _value);
    _card.backgroundColor = color;
    _hex.text = [self hex];
    // dark digits on a light color and light digits on a dark one
    uint8_t rgb[3];
    websix_color_hsv_to_rgb(_hue, _saturation, _value, rgb);
    BOOL light = (0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2]) > 150;
    _hex.textColor = light ? [UIColor colorWithWhite:0.1f alpha:1] : [UIColor whiteColor];
    NSMutableArray *rainbow = [NSMutableArray array];
    for (int i = 0; i <= 6; ++i)
        [rainbow addObject:W6ColorFrom(i * 60.0f, 1, 1)];
    W6ColorTrack *hue = [_tracks objectAtIndex:0], *saturation = [_tracks objectAtIndex:1], *value = [_tracks objectAtIndex:2];
    [hue setStops:rainbow];
    [saturation setStops:[NSArray arrayWithObjects:W6ColorFrom(_hue, 0, _value), W6ColorFrom(_hue, 1, _value), nil]];
    [value setStops:[NSArray arrayWithObjects:W6ColorFrom(_hue, _saturation, 0), W6ColorFrom(_hue, _saturation, 1), nil]];
    hue.fraction = _hue / 360;
    saturation.fraction = _saturation;
    value.fraction = _value;
    [hue setHandleColor:W6ColorFrom(_hue, 1, 1)];
    [saturation setHandleColor:color];
    [value setHandleColor:color];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat width = self.bounds.size.width;
    _card.frame = CGRectMake(W6ColorMargin, 4, width - 2 * W6ColorMargin, W6CardHeight);
    _hex.frame = _card.bounds;
    CGFloat y = 4 + W6CardHeight + 16;
    for (W6ColorTrack *track in _tracks) {
        track.frame = CGRectMake(W6ColorMargin - 2, y, width - 2 * W6ColorMargin + 4, W6TrackHeight + 20);
        y += W6TrackHeight + 20;
    }
}
@end
