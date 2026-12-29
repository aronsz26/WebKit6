#import "W6Sheets.h"
#import "W6Classic.h"
#import "W6Compat.h"
#import "W6ColorPicker.h"
#import "W6Controls.h"
#import "W6Motion.h"
#import "W6Strings.h"
#import "W6Theme.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/message.h>
#include "websix_core.h"
#include <math.h>

BOOL W6SheetSystemLook = NO;
static const CGFloat W6SheetMaxWidth = 560;
static const CGFloat W6SheetHandleArea = 20;
static const CGFloat W6SheetTitleArea = 52;
static const CGFloat W6SheetBar = 44;

// the panel is a picture of a rounded rectangle behind its parts, not a view cut by a mask: a mask on a panel
// that rises and scrolls makes the render server draw it twice per frame and stuttered the lists on an old
// phone. kept by color and corners
static UIImage *W6PanelImage(UIColor *color, BOOL allCorners) {
    static NSMutableDictionary *cache;
    if (!cache)
        cache = [[NSMutableDictionary alloc] init];
    CGFloat c[4] = { 0, 0, 0, 1 };
    [color getRed:&c[0] green:&c[1] blue:&c[2] alpha:&c[3]];
    NSString *key = [NSString stringWithFormat:@"%d:%.3f:%.3f:%.3f:%.3f", allCorners ? 1 : 0, c[0], c[1], c[2], c[3]];
    UIImage *image = [cache objectForKey:key];
    if (image)
        return image;
    if ([cache count] > 20)
        [cache removeAllObjects];
    CGFloat radius = [W6Theme sheetRadius], side = 2 * radius + 2;
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(side, side), NO, 0);
    [color setFill];
    UIRectCorner corners = allCorners ? UIRectCornerAllCorners : (UIRectCornerTopLeft | UIRectCornerTopRight);
    [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(0, 0, side, side) byRoundingCorners:corners cornerRadii:CGSizeMake(radius, radius)] fill];
    image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    [cache setObject:image forKey:key];
    return image;
}

@implementation W6Sheet
@synthesize contentHeight = _contentHeight;
@synthesize bottomInset = _bottomInset;
@synthesize closing = _closing;
@synthesize onCancel = _onCancel;
@synthesize onDone = _onDone;

- (id)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    self.backgroundColor = W6SheetSystemLook ? [UIColor clearColor] : [W6Theme scrimColor];
    self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    UIButton *scrim = [UIButton buttonWithType:UIButtonTypeCustom];
    scrim.frame = self.bounds;
    scrim.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    [scrim addTarget:self action:@selector(cancelPressed) forControlEvents:UIControlEventTouchUpInside];
    [self addSubview:scrim];
    _panel = [[UIView alloc] initWithFrame:CGRectZero];
    [self addSubview:_panel];
    _panelBack = [[UIView alloc] initWithFrame:CGRectZero];
    _panelBack.opaque = NO;
    _panelBack.backgroundColor = [UIColor clearColor];
    [_panel addSubview:_panelBack];
    _panelPlate = [[W6PlateView alloc] initWithFrame:CGRectZero];
    [_panel insertSubview:_panelPlate belowSubview:_panelBack];
    // a drag down on the head of the panel, the handle and the title, takes the sheet away
    UIPanGestureRecognizer *drag = [[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(dragPanel:)] autorelease];
    drag.delegate = self;
    [_panel addGestureRecognizer:drag];
    UIView *handle = [[[UIView alloc] initWithFrame:CGRectZero] autorelease];
    handle.tag = 7;
    handle.backgroundColor = [[W6Theme subtleTextColor] colorWithAlphaComponent:0.5f];
    handle.layer.cornerRadius = 2;
    [_panel addSubview:handle];
    if (W6SheetSystemLook) {
        handle.hidden = YES;
        [_panel removeGestureRecognizer:drag];
        _panel.backgroundColor = [UIColor colorWithRed:0.82f green:0.835f blue:0.86f alpha:1];
        UIView *bar = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, _panel.bounds.size.width, W6SheetBar)] autorelease];
        bar.backgroundColor = [UIColor colorWithWhite:0.97f alpha:1];
        bar.autoresizingMask = UIViewAutoresizingFlexibleWidth;
        CGFloat hair = 1 / [UIScreen mainScreen].scale;
        for (int i = 0; i < 2; ++i) {
            UIView *line = [[[UIView alloc] initWithFrame:CGRectMake(0, i ? W6SheetBar - hair : 0, 0, hair)] autorelease];
            line.backgroundColor = [UIColor colorWithWhite:0.7f alpha:1];
            line.autoresizingMask = UIViewAutoresizingFlexibleWidth;
            [bar addSubview:line];
        }
        [_panel addSubview:bar];
        [self setTitle:nil doneTitle:W6T(@"Готово")];
    }
    return self;
}

- (void)dealloc {
    [_panel release];
    [_panelBack release];
    [_panelPlate release];
    [_content release];
    [_titleLabel release];
    [_doneButton release];
    [_onCancel release];
    [_onDone release];
    [super dealloc];
}

- (UIView *)content { return _content; }

- (void)setContent:(UIView *)content {
    if (content == _content)
        return;
    [_content removeFromSuperview];
    [_content release];
    _content = [content retain];
    if (_content)
        [_panel addSubview:_content];
    [self setNeedsLayout];
}

- (void)setTitle:(NSString *)title doneTitle:(NSString *)doneTitle {
    if (!_titleLabel) {
        _titleLabel = [[UILabel alloc] initWithFrame:CGRectZero];
        _titleLabel.font = [W6Theme boldSystemFontOfSize:18];
        _titleLabel.backgroundColor = [UIColor clearColor];
        [_panel addSubview:_titleLabel];
    }
    _titleLabel.text = title;
    _titleLabel.textColor = [W6Theme textColor];
    if ([doneTitle length] && !_doneButton) {
        _doneButton = [[W6StateButton alloc] initWithFrame:CGRectZero];
        _doneButton.titleLabel.font = [W6Theme boldSystemFontOfSize:16];
        [_doneButton addTarget:self action:@selector(donePressed) forControlEvents:UIControlEventTouchUpInside];
        [_panel addSubview:_doneButton];
    }
    [_doneButton setTitle:doneTitle forState:UIControlStateNormal];
    [_doneButton setTitleColor:[W6Theme accentColor] forState:UIControlStateNormal];
    if (W6SheetSystemLook) {
        _titleLabel.text = nil;
        [_doneButton setTitle:W6T(@"Готово") forState:UIControlStateNormal];
        _doneButton.titleLabel.font = [UIFont boldSystemFontOfSize:17];
        [_doneButton setTitleColor:[UIColor colorWithRed:0 green:0.478f blue:1 alpha:1] forState:UIControlStateNormal];
    }
    [self setNeedsLayout];
}

// the system before ios 6 knows only the old name of the mode, the arm64 slice only the new one
- (void)truncateTitleInMiddle {
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 70000
    _titleLabel.lineBreakMode = NSLineBreakByTruncatingMiddle;
#else
    _titleLabel.lineBreakMode = UILineBreakModeMiddleTruncation;
#endif
}

- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat width = self.bounds.size.width, height = self.bounds.size.height;
    CGFloat panelWidth = MIN(width, W6SheetMaxWidth);
    CGFloat header = W6SheetSystemLook ? W6SheetBar : _titleLabel ? W6SheetHandleArea + W6SheetTitleArea : W6SheetHandleArea + 4;
    CGFloat room = MAX((CGFloat)0, height * (W6SheetSystemLook ? 0.5f : 0.7f) - header - _bottomInset);
    CGFloat contentHeight = MIN(_contentHeight, room);
    CGFloat panelHeight = header + contentHeight + _bottomInset;
    // bounds and center, not the frame: the frame of a view with a transform is undefined and the panel holds
    // a transform for the whole way out (the end is set at once and the animation plays toward it), so a
    // layout during the exit put the panel back and it jumped
    _panel.bounds = CGRectMake(0, 0, panelWidth, panelHeight);
    _panel.center = CGPointMake(floorf((width - panelWidth) / 2) + panelWidth / 2, height - panelHeight + panelHeight / 2);
    // a column on an ipad floats with all four corners rounded, a sheet on a phone is cut at the top only
    _panelBack.frame = _panel.bounds;
    BOOL classic = [W6Theme isClassic];
    _panelPlate.hidden = !classic;
    _panelBack.hidden = classic;
    if (W6SheetSystemLook) {
        _panelPlate.hidden = _panelBack.hidden = YES;
    } else if (classic) {
        // a sheet on a phone is cut at the foot of the screen: the plate runs past the edges, so only its top corners and outline show
        BOOL floating = panelWidth < width;
        CGFloat bleed = floating ? 0 : 3;
        _panelPlate.frame = CGRectMake(-bleed, 0, panelWidth + 2 * bleed, panelHeight + (floating ? 0 : 24));
        [(W6PlateView *)_panelPlate applyTheme];
    } else {
        [W6Theme stretchImage:W6PanelImage([W6Theme cardColor], panelWidth < width) caps:[W6Theme sheetRadius] onView:_panelBack];
    }
    _headerHeight = header;
    [_panel viewWithTag:7].frame = CGRectMake((panelWidth - 32) / 2, 10, 32, 4);
    if (_titleLabel) {
        CGFloat doneWidth = _doneButton ? 96 : 0;
        _titleLabel.frame = CGRectMake(24, W6SheetHandleArea, panelWidth - 48 - doneWidth, W6SheetTitleArea);
        _doneButton.frame = CGRectMake(panelWidth - doneWidth - 12, W6SheetHandleArea, doneWidth, W6SheetTitleArea);
        if (W6SheetSystemLook) {
            [_doneButton sizeToFit];
            CGFloat fit = _doneButton.bounds.size.width + 32;
            _doneButton.frame = CGRectMake(panelWidth - fit, 0, fit, W6SheetBar);
        }
    }
    _content.frame = CGRectMake(0, header, panelWidth, contentHeight);
}

// the drag starts on the panel head only, so the list or fields below scroll as before, and only when it goes
// more down or up than aside
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)recognizer {
    if (_closing || ![recognizer isKindOfClass:[UIPanGestureRecognizer class]])
        return YES;
    UIPanGestureRecognizer *drag = (UIPanGestureRecognizer *)recognizer;
    CGPoint velocity = [drag velocityInView:self];
    return [drag locationInView:_panel].y <= _headerHeight && fabs(velocity.y) > fabs(velocity.x);
}

- (void)dragPanel:(UIPanGestureRecognizer *)drag {
    CGFloat travel = [drag translationInView:self].y;
    switch (drag.state) {
    case UIGestureRecognizerStateChanged:
        // upward the panel only gives a little, as if it were held
        _panel.transform = CGAffineTransformMakeTranslation(0, travel > 0 ? travel : travel / 6);
        self.backgroundColor = [[W6Theme scrimColor] colorWithAlphaComponent:CGColorGetAlpha([W6Theme scrimColor].CGColor) * (1 - MIN((CGFloat)1, MAX((CGFloat)0, travel) / MAX((CGFloat)1, _panel.bounds.size.height)) * 0.6f)];
        break;
    case UIGestureRecognizerStateEnded:
    case UIGestureRecognizerStateCancelled:
    case UIGestureRecognizerStateFailed: {
        CGFloat speed = [drag velocityInView:self].y;
        BOOL leave = drag.state == UIGestureRecognizerStateEnded && (travel > _panel.bounds.size.height * 0.3f || speed > 700);
        if (leave) {
            [self cancelPressed];
        } else {
            self.backgroundColor = [W6Theme scrimColor];
            W6MotionAnimateView(_panel, CGAffineTransformIdentity, 1, WEBSIX_MOTION_WOBBLE, 0, nil);
        }
        break;
    }
    default:
        break;
    }
}

- (void)presentInView:(UIView *)host {
    self.frame = host.bounds;
    [host addSubview:self];
    [self layoutIfNeeded];
    self.alpha = 0;
    [W6Theme animate:^{ self.alpha = 1; } completion:nil];
    W6MotionAnimateEnter(_panel, CGAffineTransformMakeTranslation(0, _panel.bounds.size.height), 1, WEBSIX_MOTION_POPUP_ENTER, 0);
}

- (void)dismissAnimated:(BOOL)animated {
    if (_closing)
        return;
    _closing = YES;
    // the block that is running its way out must not hold the sheet's own references
    [self retain];
    void (^finish)(void) = ^{
        [self removeFromSuperview];
        [self release];
    };
    if (!animated || !self.superview) {
        finish();
        return;
    }
    W6MotionAnimateView(_panel, CGAffineTransformMakeTranslation(0, _panel.bounds.size.height), 1, WEBSIX_MOTION_POPUP_EXIT, 0, ^(BOOL done) {
        (void)done;
        finish();
    });
    [W6Theme animate:^{ self.alpha = 0; } completion:nil];
}

- (void)cancelPressed {
    if (_closing)
        return;
    // the system takes what the wheels show, wherever the person taps
    if (W6SheetSystemLook && _onDone) {
        [self donePressed];
        return;
    }
    void (^block)(void) = [[_onCancel retain] autorelease];
    [self dismissAnimated:YES];
    if (block)
        block();
}

- (void)donePressed {
    if (_closing)
        return;
    void (^block)(void) = [[_onDone retain] autorelease];
    [self dismissAnimated:YES];
    if (block)
        block();
}
@end

// a select as the wheel of the system. group labels and separators cannot be chosen, the wheel goes on to the next item
@interface W6ChoiceWheel : UIPickerView <UIPickerViewDataSource, UIPickerViewDelegate> {
    NSArray *_texts;
    NSArray *_flags;
    NSInteger _before;
}
- (id)initWithTexts:(NSArray *)texts flags:(NSArray *)flags selected:(NSInteger)selected;
- (NSInteger)chosenRow;
@end

@implementation W6ChoiceWheel
- (id)initWithTexts:(NSArray *)texts flags:(NSArray *)flags selected:(NSInteger)selected {
    self = [super initWithFrame:CGRectMake(0, 0, 320, 216)];
    if (!self)
        return nil;
    _texts = [texts retain];
    _flags = [flags retain];
    self.dataSource = self;
    self.delegate = self;
    [self reloadAllComponents];
    _before = selected >= 0 && selected < (NSInteger)[texts count] ? selected : 0;
    [self selectRow:_before inComponent:0 animated:NO];
    return self;
}
- (void)dealloc {
    self.dataSource = nil;
    self.delegate = nil;
    [_texts release];
    [_flags release];
    [super dealloc];
}
- (BOOL)takes:(NSInteger)row {
    return row >= 0 && row < (NSInteger)[_flags count] && !([[_flags objectAtIndex:row] intValue] & (WEBSIX_CHOICE_GROUP | WEBSIX_CHOICE_SEPARATOR | WEBSIX_CHOICE_DISABLED));
}
- (NSInteger)nearest:(NSInteger)row {
    int way = row < _before ? -1 : 1, count = (int)[_texts count];
    for (int i = 0; i < 2; ++i, way = -way) {
        for (NSInteger at = row; at >= 0 && at < count; at += way) {
            if ([self takes:at])
                return at;
        }
    }
    return -1;
}
- (NSInteger)chosenRow { return [self nearest:[self selectedRowInComponent:0]]; }
- (NSInteger)numberOfComponentsInPickerView:(UIPickerView *)picker { (void)picker; return 1; }
- (NSInteger)pickerView:(UIPickerView *)picker numberOfRowsInComponent:(NSInteger)component { (void)picker; (void)component; return (NSInteger)[_texts count]; }
- (UIView *)pickerView:(UIPickerView *)picker viewForRow:(NSInteger)row forComponent:(NSInteger)component reusingView:(UIView *)view {
    (void)component;
    UILabel *label = [view isKindOfClass:[UILabel class]] ? (UILabel *)view : [[[UILabel alloc] initWithFrame:CGRectMake(0, 0, picker.bounds.size.width - 40, 32)] autorelease];
    int flags = [[_flags objectAtIndex:row] intValue];
    label.text = (flags & WEBSIX_CHOICE_SEPARATOR) ? @"\u2014" : [_texts objectAtIndex:row];
    label.textAlignment = 1;
    label.adjustsFontSizeToFitWidth = YES;
    label.minimumScaleFactor = 0.6f;
    label.font = (flags & WEBSIX_CHOICE_GROUP) ? [UIFont boldSystemFontOfSize:17] : [UIFont systemFontOfSize:21];
    label.textColor = [self takes:row] ? [UIColor blackColor] : [UIColor grayColor];
    return label;
}
- (void)pickerView:(UIPickerView *)picker didSelectRow:(NSInteger)row inComponent:(NSInteger)component {
    NSInteger to = [self nearest:row];
    if (to >= 0 && to != row)
        [picker selectRow:to inComponent:component animated:YES];
    if (to >= 0)
        _before = to;
}
@end

// the rows of a list: texts with group labels, separators and unavailable items, the chosen one on a pill of the accent
@interface W6ChoiceTable : UITableView <UITableViewDataSource, UITableViewDelegate> {
    NSArray *_texts;
    NSArray *_flags;
    NSInteger _selected;
    // a glyph for each row of a list of actions, nil for a list of choices
    NSArray *_icons;
    // a list that takes several choices: the chosen rows, and taps toggle them instead of answering
    BOOL _multiple;
    NSMutableIndexSet *_chosen;
    void (^_choose)(NSInteger index);
}
@property(nonatomic, copy) void (^choose)(NSInteger index);
@property(nonatomic, readonly) NSIndexSet *chosen;
@property(nonatomic, retain) NSArray *icons;
- (id)initWithTexts:(NSArray *)texts flags:(NSArray *)flags selected:(NSInteger)selected;
- (id)initMultipleWithTexts:(NSArray *)texts flags:(NSArray *)flags;
@end

@implementation W6ChoiceTable
@synthesize choose = _choose;
@synthesize icons = _icons;

- (id)initWithTexts:(NSArray *)texts flags:(NSArray *)flags selected:(NSInteger)selected {
    self = [super initWithFrame:CGRectZero style:UITableViewStylePlain];
    if (!self)
        return nil;
    _texts = [texts retain];
    _flags = [flags retain];
    _selected = selected;
    self.backgroundColor = [UIColor clearColor];
    self.separatorStyle = UITableViewCellSeparatorStyleNone;
    self.dataSource = self;
    self.delegate = self;
    return self;
}

- (id)initMultipleWithTexts:(NSArray *)texts flags:(NSArray *)flags {
    self = [self initWithTexts:texts flags:flags selected:-1];
    if (!self)
        return nil;
    _multiple = YES;
    _chosen = [[NSMutableIndexSet alloc] init];
    for (NSUInteger i = 0; i < [flags count]; ++i) {
        if ([[flags objectAtIndex:i] intValue] & WEBSIX_CHOICE_SELECTED)
            [_chosen addIndex:i];
    }
    return self;
}

- (NSIndexSet *)chosen { return _chosen; }

- (void)dealloc {
    self.dataSource = nil;
    self.delegate = nil;
    [_chosen release];
    [_icons release];
    [_texts release];
    [_flags release];
    [_choose release];
    [super dealloc];
}

- (int)flagsOfRow:(NSInteger)row { return [[_flags objectAtIndex:row] intValue]; }

- (NSInteger)tableView:(UITableView *)table numberOfRowsInSection:(NSInteger)section {
    (void)table;
    (void)section;
    return (NSInteger)[_texts count];
}

- (CGFloat)tableView:(UITableView *)table heightForRowAtIndexPath:(NSIndexPath *)path {
    (void)table;
    int flags = [self flagsOfRow:path.row];
    if (flags & WEBSIX_CHOICE_SEPARATOR)
        return 9;
    return flags & WEBSIX_CHOICE_GROUP ? 40 : 52;
}

- (UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
    static NSString *identifier = @"choice";
    UITableViewCell *cell = [table dequeueReusableCellWithIdentifier:identifier];
    if (!cell) {
        cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:identifier] autorelease];
        cell.backgroundColor = [UIColor clearColor];
        cell.selectionStyle = UITableViewCellSelectionStyleNone;
        // the pill and the check are made once for a reused row, new views per scrolled in row stuttered a
        // list of a hundred languages
        UIView *pill = [[[UIView alloc] initWithFrame:CGRectZero] autorelease];
        pill.layer.cornerRadius = W6SheetSystemLook ? 0 : 26;
        cell.backgroundView = pill;
        cell.accessoryView = [[[UIImageView alloc] initWithImage:[W6Theme icon:W6IconCheck size:24 color:[W6Theme accentColor]]] autorelease];
    }
    int flags = [self flagsOfRow:path.row];
    BOOL selected = _multiple ? [_chosen containsIndex:(NSUInteger)path.row] : path.row == _selected;
    cell.textLabel.text = (flags & WEBSIX_CHOICE_SEPARATOR) ? nil : [_texts objectAtIndex:path.row];
    cell.textLabel.backgroundColor = [UIColor clearColor];
    if (flags & WEBSIX_CHOICE_GROUP) {
        cell.textLabel.font = [W6Theme boldSystemFontOfSize:13];
        cell.textLabel.textColor = [W6Theme subtleTextColor];
    } else {
        cell.textLabel.font = [W6Theme systemFontOfSize:16];
        cell.textLabel.textColor = (flags & WEBSIX_CHOICE_DISABLED) ? [[W6Theme textColor] colorWithAlphaComponent:0.38f] : [W6Theme textColor];
    }
    // the chosen row lies on a pill and carries a check, as the options of the settings do
    cell.backgroundView.backgroundColor = selected ? [W6Theme stateColor] : [UIColor clearColor];
    cell.accessoryView.hidden = !selected;
    if (_icons && (NSUInteger)path.row < [_icons count])
        cell.imageView.image = [W6Theme icon:(W6Icon)[[_icons objectAtIndex:path.row] intValue] size:24 color:[W6Theme accentColor]];
    return cell;
}

- (void)tableView:(UITableView *)table willDisplayCell:(UITableViewCell *)cell forRowAtIndexPath:(NSIndexPath *)path {
    (void)path;
    // the pill keeps a margin to the edges of the sheet
    cell.backgroundView.frame = W6SheetSystemLook ? cell.bounds : CGRectInset(cell.bounds, 12, 2);
    (void)table;
}

- (NSIndexPath *)tableView:(UITableView *)table willSelectRowAtIndexPath:(NSIndexPath *)path {
    (void)table;
    int flags = [self flagsOfRow:path.row];
    return (flags & (WEBSIX_CHOICE_GROUP | WEBSIX_CHOICE_SEPARATOR | WEBSIX_CHOICE_DISABLED)) ? nil : path;
}

- (void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)path {
    [table deselectRowAtIndexPath:path animated:NO];
    if (_multiple) {
        if ([_chosen containsIndex:(NSUInteger)path.row])
            [_chosen removeIndex:(NSUInteger)path.row];
        else
            [_chosen addIndex:(NSUInteger)path.row];
        [table reloadRowsAtIndexPaths:[NSArray arrayWithObject:path] withRowAnimation:UITableViewRowAnimationNone];
        return;
    }
    if (_choose)
        _choose(path.row);
}

- (void)revealSelected {
    if (_selected >= 0 && _selected < (NSInteger)[_texts count])
        [self scrollToRowAtIndexPath:[NSIndexPath indexPathForRow:_selected inSection:0] atScrollPosition:UITableViewScrollPositionMiddle animated:NO];
}
@end

// formats of the five date fields, in the form the page reads and writes them, whatever the language of the phone
static NSDateFormatter *W6DateFormatter(NSString *format) {
    NSDateFormatter *formatter = [[[NSDateFormatter alloc] init] autorelease];
    formatter.locale = [[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease];
    formatter.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    formatter.dateFormat = format;
    return formatter;
}

static NSCalendar *W6IsoWeekCalendar(void) {
    NSCalendar *calendar = [[[NSCalendar alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
    calendar.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    // an ISO week starts on Monday and the first one holds the fourth of January
    calendar.firstWeekday = 2;
    calendar.minimumDaysInFirstWeek = 4;
    return calendar;
}

static NSString *W6WeekString(NSDate *date) {
    NSDateComponents *parts = [W6IsoWeekCalendar() components:NSYearForWeekOfYearCalendarUnit | NSWeekOfYearCalendarUnit fromDate:date];
    return [NSString stringWithFormat:@"%04ld-W%02ld", (long)parts.yearForWeekOfYear, (long)parts.weekOfYear];
}

static NSDate *W6WeekDate(NSString *value) {
    int year = 0, week = 0;
    if (sscanf([value UTF8String], "%d-W%d", &year, &week) != 2 || year < 1 || week < 1 || week > 53)
        return nil;
    NSDateComponents *parts = [[[NSDateComponents alloc] init] autorelease];
    parts.yearForWeekOfYear = year;
    parts.weekOfYear = week;
    parts.weekday = 2;
    return [W6IsoWeekCalendar() dateFromComponents:parts];
}

@implementation W6Pickers

+ (W6Sheet *)presentChoicesInView:(UIView *)host title:(NSString *)title texts:(NSArray *)texts flags:(NSArray *)flags selected:(NSInteger)selected
                      bottomInset:(CGFloat)bottomInset completion:(void (^)(NSInteger))completion {
    W6Sheet *sheet = [[[W6Sheet alloc] initWithFrame:host.bounds] autorelease];
    // places and files to pick from: the menu of the system
    if (W6SheetSystemLook && [title length])
        return [self presentActionsInView:host title:title texts:texts icons:nil bottomInset:bottomInset completion:completion];
    if (W6SheetSystemLook) {
        W6ChoiceWheel *wheel = [[[W6ChoiceWheel alloc] initWithTexts:texts flags:flags selected:selected] autorelease];
        __block W6ChoiceWheel *weakWheel = wheel;
        void (^answer)(NSInteger) = [[completion copy] autorelease];
        sheet.contentHeight = 216;
        sheet.content = wheel;
        sheet.onDone = ^{ answer([weakWheel chosenRow]); };
        [sheet presentInView:host];
        return sheet;
    }
    W6ChoiceTable *table = [[[W6ChoiceTable alloc] initWithTexts:texts flags:flags selected:selected] autorelease];
    CGFloat height = 8;
    for (NSUInteger i = 0; i < [flags count]; ++i) {
        int flag = [[flags objectAtIndex:i] intValue];
        height += (flag & WEBSIX_CHOICE_SEPARATOR) ? 9 : ((flag & WEBSIX_CHOICE_GROUP) ? 40 : 52);
    }
    sheet.contentHeight = height;
    sheet.bottomInset = W6SheetSystemLook ? 0 : MAX(bottomInset, (CGFloat)8);
    if ([title length])
        [sheet setTitle:title doneTitle:nil];
    sheet.content = table;
    void (^done)(NSInteger) = [[completion copy] autorelease];
    __block BOOL answered = NO;
    // the sheet owns the table and the table owns this block, so the block must not own the sheet
    __block W6Sheet *weak = sheet;
    table.choose = ^(NSInteger index) {
        if (answered)
            return;
        answered = YES;
        [weak dismissAnimated:YES];
        done(index);
    };
    sheet.onCancel = ^{
        if (answered)
            return;
        answered = YES;
        done(-1);
    };
    [sheet presentInView:host];
    [table revealSelected];
    return sheet;
}

+ (W6Sheet *)presentActionsInView:(UIView *)host title:(NSString *)title texts:(NSArray *)texts icons:(NSArray *)icons bottomInset:(CGFloat)bottomInset
                       completion:(void (^)(NSInteger))completion {
#ifdef __LP64__
    UIViewController *owner = host.window.rootViewController;
    while (owner.presentedViewController)
        owner = owner.presentedViewController;
    if (W6SheetSystemLook && owner) {
        UIAlertController *menu = [UIAlertController alertControllerWithTitle:[title length] ? title : nil message:nil preferredStyle:UIAlertControllerStyleActionSheet];
        void (^answer)(NSInteger) = [[completion copy] autorelease];
        for (NSUInteger i = 0; i < [texts count]; ++i)
            [menu addAction:[UIAlertAction actionWithTitle:[texts objectAtIndex:i] style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
                (void)action;
                answer((NSInteger)i);
            }]];
        [menu addAction:[UIAlertAction actionWithTitle:W6T(@"Отмена") style:UIAlertActionStyleCancel handler:^(UIAlertAction *action) {
            (void)action;
            answer(-1);
        }]];
        [owner presentViewController:menu animated:YES completion:nil];
        return nil;
    }
#endif
    NSMutableArray *flags = [NSMutableArray arrayWithCapacity:[texts count]];
    for (NSUInteger i = 0; i < [texts count]; ++i)
        [flags addObject:[NSNumber numberWithInt:0]];
    W6Sheet *sheet = [[[W6Sheet alloc] initWithFrame:host.bounds] autorelease];
    W6ChoiceTable *table = [[[W6ChoiceTable alloc] initWithTexts:texts flags:flags selected:-1] autorelease];
    table.icons = icons;
    sheet.contentHeight = 8 + 52 * [texts count];
    sheet.bottomInset = W6SheetSystemLook ? 0 : MAX(bottomInset, (CGFloat)8);
    if ([title length]) {
        [sheet setTitle:title doneTitle:nil];
        [sheet truncateTitleInMiddle];
    }
    sheet.content = table;
    void (^done)(NSInteger) = [[completion copy] autorelease];
    __block BOOL answered = NO;
    // the sheet owns the table and the table owns this block, so the block must not own the sheet
    __block W6Sheet *weak = sheet;
    table.choose = ^(NSInteger index) {
        if (answered)
            return;
        answered = YES;
        [weak dismissAnimated:YES];
        done(index);
    };
    sheet.onCancel = ^{
        if (answered)
            return;
        answered = YES;
        done(-1);
    };
    [sheet presentInView:host];
    return sheet;
}

+ (W6Sheet *)presentMultipleChoicesInView:(UIView *)host title:(NSString *)title texts:(NSArray *)texts flags:(NSArray *)flags
                              bottomInset:(CGFloat)bottomInset completion:(void (^)(NSIndexSet *))completion {
    W6Sheet *sheet = [[[W6Sheet alloc] initWithFrame:host.bounds] autorelease];
    W6ChoiceTable *table = [[[W6ChoiceTable alloc] initMultipleWithTexts:texts flags:flags] autorelease];
    CGFloat height = 8;
    for (NSUInteger i = 0; i < [flags count]; ++i) {
        int flag = [[flags objectAtIndex:i] intValue];
        height += (flag & WEBSIX_CHOICE_SEPARATOR) ? 9 : ((flag & WEBSIX_CHOICE_GROUP) ? 40 : 52);
    }
    sheet.contentHeight = height;
    sheet.bottomInset = W6SheetSystemLook ? 0 : MAX(bottomInset, (CGFloat)8);
    [sheet setTitle:title doneTitle:W6T(@"Готово")];
    sheet.content = table;
    void (^done)(NSIndexSet *) = [[completion copy] autorelease];
    __block BOOL answered = NO;
    // the sheet owns the table and the table is read when the done button is pressed, so the block keeps no reference to it
    __block W6ChoiceTable *weakTable = table;
    sheet.onDone = ^{
        if (answered)
            return;
        answered = YES;
        done([[weakTable.chosen copy] autorelease]);
    };
    sheet.onCancel = ^{
        if (answered)
            return;
        answered = YES;
        done(nil);
    };
    [sheet presentInView:host];
    return sheet;
}

+ (W6Sheet *)presentColorInView:(UIView *)host value:(NSString *)value bottomInset:(CGFloat)bottomInset completion:(void (^)(NSString *))completion {
    W6Sheet *sheet = [[[W6Sheet alloc] initWithFrame:host.bounds] autorelease];
    W6ColorPicker *picker = [[[W6ColorPicker alloc] initWithFrame:CGRectMake(0, 0, 320, [W6ColorPicker preferredHeight])] autorelease];
    if ([value length])
        picker.hex = value;
    sheet.contentHeight = [W6ColorPicker preferredHeight];
    sheet.bottomInset = W6SheetSystemLook ? 0 : MAX(bottomInset, (CGFloat)8);
    [sheet setTitle:W6T(@"Цвет") doneTitle:W6T(@"Готово")];
    sheet.content = picker;
    void (^done)(NSString *) = [[completion copy] autorelease];
    __block BOOL answered = NO;
    __block W6ColorPicker *weakPicker = picker;
    sheet.onDone = ^{
        if (answered)
            return;
        answered = YES;
        done(weakPicker.hex);
    };
    sheet.onCancel = ^{
        if (answered)
            return;
        answered = YES;
        done(nil);
    };
    [sheet presentInView:host];
    return sheet;
}

+ (W6Sheet *)presentDateInView:(UIView *)host type:(NSString *)type value:(NSString *)value minimum:(double)minimum maximum:(double)maximum step:(double)step
                   bottomInset:(CGFloat)bottomInset completion:(void (^)(NSString *))completion {
    BOOL isTime = [type isEqualToString:@"time"], isDateTime = [type isEqualToString:@"datetime-local"];
    BOOL isMonth = [type isEqualToString:@"month"], isWeek = [type isEqualToString:@"week"];
    NSString *format = isTime ? ([value length] > 5 ? @"HH:mm:ss" : @"HH:mm") : (isDateTime ? @"yyyy-MM-dd'T'HH:mm" : (isMonth ? @"yyyy-MM" : @"yyyy-MM-dd"));
    NSString *title = isTime ? W6T(@"Время") : (isDateTime ? W6T(@"Дата и время") : (isMonth ? W6T(@"Месяц") : (isWeek ? W6T(@"Неделя") : W6T(@"Дата"))));
    UIDatePicker *picker = [[[UIDatePicker alloc] initWithFrame:CGRectMake(0, 0, 320, 216)] autorelease];
    picker.datePickerMode = isTime ? UIDatePickerModeTime : (isDateTime ? UIDatePickerModeDateAndTime : UIDatePickerModeDate);
    // the value of the field is what the wheels show, so they run in the zone of the formatter
    picker.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    picker.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    // the compact style of ios 14 does not fit a sheet, the wheels do
    if ([picker respondsToSelector:NSSelectorFromString(@"setPreferredDatePickerStyle:")])
        ((void (*)(id, SEL, NSInteger))(void *)objc_msgSend)(picker, NSSelectorFromString(@"setPreferredDatePickerStyle:"), 1);
    NSDate *start = nil;
    if ([value length])
        start = isWeek ? W6WeekDate(value) : [W6DateFormatter(format) dateFromString:value];
    if (start)
        picker.date = start;
    // the limits of the type itself (year 1 and year 275760) are far outside what a picker can show
    double low = -2208988800000.0, high = 7258118400000.0;
    if (!isTime && !isMonth) {
        if (minimum > low && minimum < high)
            picker.minimumDate = [NSDate dateWithTimeIntervalSince1970:minimum / 1000.0];
        if (maximum > low && maximum < high)
            picker.maximumDate = [NSDate dateWithTimeIntervalSince1970:maximum / 1000.0];
    }
    // the step of a time field is in milliseconds, the wheels count minutes and take only the divisors of an hour
    if (isTime && step >= 60000 && step <= 1800000 && !fmod(step, 60000)) {
        int minutes = (int)(step / 60000);
        if (60 % minutes == 0)
            picker.minuteInterval = minutes;
    }
    W6Sheet *sheet = [[[W6Sheet alloc] initWithFrame:host.bounds] autorelease];
    sheet.contentHeight = 216;
    sheet.bottomInset = W6SheetSystemLook ? 0 : MAX(bottomInset, (CGFloat)8);
    [sheet setTitle:title doneTitle:W6T(@"Готово")];
    sheet.content = picker;
    void (^done)(NSString *) = [[completion copy] autorelease];
    __block BOOL answered = NO;
    // the sheet owns the picker and the sheet owns this block
    __block UIDatePicker *weakPicker = picker;
    sheet.onDone = ^{
        if (answered)
            return;
        answered = YES;
        NSDate *date = weakPicker.date;
        done(isWeek ? W6WeekString(date) : [W6DateFormatter(format) stringFromDate:date]);
    };
    sheet.onCancel = ^{
        if (answered)
            return;
        answered = YES;
        done(nil);
    };
    [sheet presentInView:host];
    return sheet;
}
@end

// what the accept attribute lets the person pick from the photos: nothing listed, an image or video type, or
// an image extension
static BOOL W6AcceptsPhotos(NSString *accept) {
    if (![accept length])
        return YES;
    NSString *lower = [accept lowercaseString];
    NSArray *markers = [NSArray arrayWithObjects:@"image", @"video", @"*/*", @".jpg", @".jpeg", @".png", @".gif", @".heic", @".webp", @".mov", @".mp4", nil];
    for (NSString *marker in markers) {
        if ([lower rangeOfString:marker].location != NSNotFound)
            return YES;
    }
    return NO;
}

// the photo picker lists videos too when the field takes them, it shows pictures only until it is told
static BOOL W6AcceptsVideo(NSString *accept) {
    if (![accept length])
        return YES;
    NSString *lower = [accept lowercaseString];
    NSArray *markers = [NSArray arrayWithObjects:@"video", @"*/*", @".mov", @".mp4", @".m4v", nil];
    for (NSString *marker in markers) {
        if ([lower rangeOfString:marker].location != NSNotFound)
            return YES;
    }
    return NO;
}

// the media folder of the user. ios before 8 has no system file picker, so a file that is not a photo is
// reached from here, as far as the process can read the folders
static NSString *const W6StorageRoot = @"/var/mobile/Media";

static BOOL W6StorageReadable(void) {
    return [[NSFileManager defaultManager] contentsOfDirectoryAtPath:W6StorageRoot error:NULL] != nil;
}

// a folder of downloads without a file in it is no source: its sheet would close the picker without a word
static NSString *W6DownloadsFolder(void) {
    NSArray *roots = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    NSString *documents = [roots count] ? [roots objectAtIndex:0] : NSTemporaryDirectory();
    return [documents stringByAppendingPathComponent:@"Downloads"];
}

static BOOL W6DownloadsHaveFiles(void) {
    NSString *directory = W6DownloadsFolder();
    for (NSString *name in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:directory error:NULL]) {
        if (![name hasPrefix:@"."] && ![name hasSuffix:@".part"])
            return YES;
    }
    return NO;
}

static NSString *W6UploadDirectory(void) {
    NSString *directory = [NSTemporaryDirectory() stringByAppendingPathComponent:@"WebSixUploads"];
    [[NSFileManager defaultManager] createDirectoryAtPath:directory withIntermediateDirectories:YES attributes:nil error:NULL];
    return directory;
}

// a photo that is not one day old is still wanted by a page that is open, older ones are dropped when the next photo comes
static void W6PruneUploads(NSString *directory) {
    NSFileManager *files = [NSFileManager defaultManager];
    NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:-86400];
    for (NSString *name in [files contentsOfDirectoryAtPath:directory error:NULL]) {
        NSString *path = [directory stringByAppendingPathComponent:name];
        NSDate *modified = [[files attributesOfItemAtPath:path error:NULL] objectForKey:NSFileModificationDate];
        if (modified && [modified compare:limit] == NSOrderedAscending)
            [files removeItemAtPath:path error:NULL];
    }
}

typedef enum { W6FileSourcePhotos, W6FileSourceDownloads, W6FileSourceDocuments, W6FileSourceStorage } W6FileSource;

@implementation W6FilePicker

- (id)initWithHost:(UIViewController *)host accept:(NSString *)accept multiple:(BOOL)multiple bottomInset:(CGFloat)bottomInset completion:(void (^)(NSArray *))completion {
    self = [super init];
    if (!self)
        return nil;
    _host = host;
    _hostView = host.view;
    _accept = [accept copy];
    _multiple = multiple;
    _bottomInset = bottomInset;
    _completion = [completion copy];
    return self;
}

- (void)dealloc {
    [_accept release];
    [_completion release];
    [super dealloc];
}

// ios 10 throws from the initializer of the document picker when the app has no iCloud entitlement (a sideloaded or TrollStore build has none),
// which nothing caught and ended the app (issue 6). a refusal turns the row off for the rest of the run
static BOOL W6DocumentPickerRefused;

- (BOOL)hasDocumentPicker { return !W6DocumentPickerRefused && NSClassFromString(@"UIDocumentPickerViewController") != nil; }

// ios 8 to 10 have no Files app, the picker opens on iCloud Drive
- (NSString *)documentSourceTitle {
    Class pickerClass = NSClassFromString(@"UIDocumentPickerViewController");
    BOOL files = [pickerClass instancesRespondToSelector:NSSelectorFromString(@"setAllowsMultipleSelection:")];
    return files ? W6T(@"Файлы") : @"iCloud Drive";
}

- (void)present {
    // the picker is its own owner until it has answered
    [self retain];
    [self showSources];
}

// comes back when the system picker closes without a file, a sideload has no icloud entitlement and the picker can close at once
- (void)showSources {
    NSMutableArray *titles = [NSMutableArray array], *sources = [NSMutableArray array];
    if (W6AcceptsPhotos(_accept) && [UIImagePickerController isSourceTypeAvailable:UIImagePickerControllerSourceTypePhotoLibrary]) {
        [titles addObject:W6T(@"Фото")];
        [sources addObject:[NSNumber numberWithInt:W6FileSourcePhotos]];
    }
    if (W6DownloadsHaveFiles()) {
        [titles addObject:W6T(@"Загрузки")];
        [sources addObject:[NSNumber numberWithInt:W6FileSourceDownloads]];
    }
    if (W6StorageReadable()) {
        [titles addObject:W6T(@"Память устройства")];
        [sources addObject:[NSNumber numberWithInt:W6FileSourceStorage]];
    }
    if ([self hasDocumentPicker]) {
        [titles addObject:[self documentSourceTitle]];
        [sources addObject:[NSNumber numberWithInt:W6FileSourceDocuments]];
    }
    NSLog(@"webkit6: file chooser, accept \"%@\", multiple %d, sources: %@", _accept, (int)_multiple, [titles componentsJoinedByString:@", "]);
    if (![titles count]) {
        [self finishWithPaths:nil];
        return;
    }
    NSMutableArray *flags = [NSMutableArray array];
    for (NSUInteger i = 0; i < [titles count]; ++i)
        [flags addObject:[NSNumber numberWithInt:0]];
    _sheet = [[W6Pickers presentChoicesInView:_hostView title:W6T(@"Выберите файл") texts:titles flags:flags selected:-1 bottomInset:_bottomInset
                                  completion:^(NSInteger index) {
        [_sheet release];
        _sheet = nil;
        if (index < 0 || index >= (NSInteger)[sources count]) {
            [self finishWithPaths:nil];
            return;
        }
        [self openSource:(W6FileSource)[[sources objectAtIndex:index] intValue]];
    }] retain];
}

// webkit takes a repeated path as no change and fires cancel, so each pick gets a copy in a new folder
- (void)finishWithFreshCopiesOf:(NSArray *)paths {
    if (![paths count]) {
        [self finishWithPaths:nil];
        return;
    }
    NSArray *sources = [paths copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSFileManager *files = [NSFileManager defaultManager];
        NSString *directory = W6UploadDirectory();
        W6PruneUploads(directory);
        static unsigned counter;
        NSMutableArray *results = [NSMutableArray array];
        for (NSString *source in sources) {
            NSString *folder = [directory stringByAppendingPathComponent:[NSString stringWithFormat:@"%lld-%u", (long long)([[NSDate date] timeIntervalSince1970] * 1000), counter++]];
            NSString *target = [folder stringByAppendingPathComponent:[source lastPathComponent]];
            NSError *error = nil;
            if ([files createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:&error] && [files copyItemAtPath:source toPath:target error:&error]) {
                [results addObject:target];
            } else {
                NSLog(@"webkit6: file chooser: %@ was not copied, it goes on under its own path: %@", [source lastPathComponent], error);
                [results addObject:source];
            }
        }
        [sources release];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self finishWithPaths:results];
        });
        [pool drain];
    });
}

- (void)finishWithPaths:(NSArray *)paths {
    if (!_completion) {
        return;
    }
    void (^completion)(NSArray *) = _completion;
    _completion = nil;
    NSLog(@"webkit6: file chooser answered with %lu file(s)", (unsigned long)[paths count]);
    completion(paths ? paths : [NSArray array]);
    [completion release];
    [self release];
}

- (void)closeEverything {
    [_sheet dismissAnimated:NO];
    [_sheet release];
    _sheet = nil;
    [_popover dismissPopoverAnimated:NO];
    [_popover release];
    _popover = nil;
    if (_picker && [_picker respondsToSelector:@selector(setDelegate:)])
        [_picker performSelector:@selector(setDelegate:) withObject:nil];
    if (_host.presentedViewController == _picker)
        [_host dismissViewControllerAnimated:NO completion:nil];
    [_picker release];
    _picker = nil;
}

- (void)cancel {
    // the sheet keeps its own block, which would answer a second time
    _sheet.onCancel = nil;
    [self closeEverything];
    [self finishWithPaths:nil];
}

- (void)openSource:(W6FileSource)source {
    if (source == W6FileSourcePhotos)
        [self openPhotos];
    else if (source == W6FileSourceDownloads)
        [self openDownloads];
    else if (source == W6FileSourceStorage)
        [self openStorageAt:W6StorageRoot];
    else
        [self openDocuments];
}

#pragma mark photos

- (void)presentPicker:(UIViewController *)picker {
    _picker = [picker retain];
    BOOL pad = [W6Theme isPad] && NSClassFromString(@"UIPopoverController");
    // the photo library of an ipad is shown in a popover, a full screen one is refused by the system before ios 13
    if (pad && [picker isKindOfClass:[UIImagePickerController class]]) {
        _popover = [[UIPopoverController alloc] initWithContentViewController:picker];
        CGRect bounds = _hostView.bounds;
        [_popover presentPopoverFromRect:CGRectMake(bounds.size.width / 2, bounds.size.height - 1, 1, 1) inView:_hostView
                permittedArrowDirections:UIPopoverArrowDirectionDown animated:YES];
    } else {
        [_host presentViewController:picker animated:YES completion:nil];
    }
}

- (void)openPhotos {
    UIImagePickerController *picker = [[[UIImagePickerController alloc] init] autorelease];
    picker.sourceType = UIImagePickerControllerSourceTypePhotoLibrary;
    picker.delegate = (id)self;
    if (W6AcceptsVideo(_accept)) {
        NSArray *types = [UIImagePickerController availableMediaTypesForSourceType:UIImagePickerControllerSourceTypePhotoLibrary];
        if ([types count])
            picker.mediaTypes = types;
    }
    [self presentPicker:picker];
}

- (void)imagePickerControllerDidCancel:(UIImagePickerController *)picker {
    (void)picker;
    [self closeEverything];
    [self finishWithPaths:nil];
}

- (void)imagePickerController:(UIImagePickerController *)picker didFinishPickingMediaWithInfo:(NSDictionary *)info {
    (void)picker;
    NSURL *movie = [info objectForKey:UIImagePickerControllerMediaURL];
    UIImage *image = [info objectForKey:UIImagePickerControllerOriginalImage];
    [self closeEverything];
    if (movie) {
        [self finishWithPaths:[NSArray arrayWithObject:[movie path]]];
        return;
    }
    if (!image) {
        [self finishWithPaths:nil];
        return;
    }
    // the jpeg of a large photo takes a moment to write, so the interface does not wait for it
    [image retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSString *directory = W6UploadDirectory();
        W6PruneUploads(directory);
        NSString *path = [directory stringByAppendingPathComponent:[NSString stringWithFormat:@"IMG_%lld.jpg", (long long)([[NSDate date] timeIntervalSince1970] * 1000)]];
        NSData *data = UIImageJPEGRepresentation(image, 0.9f);
        BOOL written = [data length] && [data writeToFile:path atomically:YES];
        [image release];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!written)
                NSLog(@"webkit6: the photo could not be written to %@", path);
            [self finishWithPaths:written ? [NSArray arrayWithObject:path] : nil];
        });
        [pool drain];
    });
}

#pragma mark downloads folder

- (void)openDownloads {
    NSString *directory = W6DownloadsFolder();
    NSFileManager *files = [NSFileManager defaultManager];
    NSMutableArray *entries = [NSMutableArray array];
    for (NSString *name in [files contentsOfDirectoryAtPath:directory error:NULL]) {
        if ([name hasPrefix:@"."] || [name hasSuffix:@".part"])
            continue;
        NSString *path = [directory stringByAppendingPathComponent:name];
        NSDictionary *attributes = [files attributesOfItemAtPath:path error:NULL];
        if ([[attributes objectForKey:NSFileType] isEqualToString:NSFileTypeRegular])
            [entries addObject:[NSDictionary dictionaryWithObjectsAndKeys:name, @"name", path, @"path",
                                [attributes objectForKey:NSFileModificationDate] ? [attributes objectForKey:NSFileModificationDate] : [NSDate distantPast], @"date", nil]];
    }
    [entries sortUsingComparator:^NSComparisonResult(NSDictionary *a, NSDictionary *b) { return [[b objectForKey:@"date"] compare:[a objectForKey:@"date"]]; }];
    if ([entries count] > WEBSIX_CHOICE_MAX)
        [entries removeObjectsInRange:NSMakeRange(WEBSIX_CHOICE_MAX, [entries count] - WEBSIX_CHOICE_MAX)];
    if (![entries count]) {
        [self finishWithPaths:nil];
        return;
    }
    NSMutableArray *texts = [NSMutableArray array], *flags = [NSMutableArray array];
    for (NSDictionary *entry in entries) {
        [texts addObject:[entry objectForKey:@"name"]];
        [flags addObject:[NSNumber numberWithInt:0]];
    }
    _sheet = [[W6Pickers presentChoicesInView:_hostView title:W6T(@"Загрузки") texts:texts flags:flags selected:-1 bottomInset:_bottomInset
                                  completion:^(NSInteger index) {
        [_sheet release];
        _sheet = nil;
        if (index < 0 || index >= (NSInteger)[entries count]) {
            [self finishWithPaths:nil];
            return;
        }
        [self finishWithFreshCopiesOf:[NSArray arrayWithObject:[[entries objectAtIndex:index] objectForKey:@"path"]]];
    }] retain];
}

#pragma mark device storage

// one folder at a time as a list: a row to go up, folders, then files by name. a longer list is cut at the
// size of a page list and says so. what the process cannot read shows as a row that says it
- (void)openStorageAt:(NSString *)directory {
    NSFileManager *files = [NSFileManager defaultManager];
    NSError *error = nil;
    NSArray *names = [files contentsOfDirectoryAtPath:directory error:&error];
    NSMutableArray *folders = [NSMutableArray array], *plain = [NSMutableArray array];
    for (NSString *name in names) {
        if ([name hasPrefix:@"."])
            continue;
        NSString *path = [directory stringByAppendingPathComponent:name];
        BOOL isDirectory = NO;
        if (![files fileExistsAtPath:path isDirectory:&isDirectory])
            continue;
        [(isDirectory ? folders : plain) addObject:[NSDictionary dictionaryWithObjectsAndKeys:name, @"name", path, @"path", [NSNumber numberWithBool:isDirectory], @"directory", nil]];
    }
    NSComparisonResult (^byName)(NSDictionary *, NSDictionary *) = ^NSComparisonResult(NSDictionary *a, NSDictionary *b) {
        return [[a objectForKey:@"name"] caseInsensitiveCompare:[b objectForKey:@"name"]];
    };
    [folders sortUsingComparator:byName];
    [plain sortUsingComparator:byName];
    NSMutableArray *entries = [NSMutableArray array], *texts = [NSMutableArray array], *flags = [NSMutableArray array];
    void (^add)(NSDictionary *, NSString *, int) = ^(NSDictionary *entry, NSString *text, int flag) {
        [entries addObject:entry ? entry : [NSDictionary dictionary]];
        [texts addObject:text];
        [flags addObject:[NSNumber numberWithInt:flag]];
    };
    if (![directory isEqualToString:@"/"])
        add([NSDictionary dictionaryWithObject:[directory stringByDeletingLastPathComponent] forKey:@"up"], W6T(@"На уровень выше"), 0);
    if (!names)
        add(nil, W6T(@"Нет доступа к папке"), WEBSIX_CHOICE_DISABLED);
    else if (![folders count] && ![plain count])
        add(nil, W6T(@"Папка пуста"), WEBSIX_CHOICE_DISABLED);
    NSUInteger room = WEBSIX_CHOICE_MAX - [entries count] - 1;
    NSUInteger listed = 0;
    BOOL cut = NO;
    for (NSDictionary *entry in [folders arrayByAddingObjectsFromArray:plain]) {
        if (listed == room) {
            cut = YES;
            break;
        }
        BOOL isDirectory = [[entry objectForKey:@"directory"] boolValue];
        add(entry, isDirectory ? [[entry objectForKey:@"name"] stringByAppendingString:@"/"] : [entry objectForKey:@"name"], 0);
        ++listed;
    }
    if (cut)
        add(nil, [NSString stringWithFormat:W6T(@"Показаны первые %d"), (int)listed], WEBSIX_CHOICE_DISABLED);
    _sheet = [[W6Pickers presentChoicesInView:_hostView title:directory texts:texts flags:flags selected:-1 bottomInset:_bottomInset
                                  completion:^(NSInteger index) {
        [_sheet release];
        _sheet = nil;
        if (index < 0 || index >= (NSInteger)[entries count]) {
            [self finishWithPaths:nil];
            return;
        }
        NSDictionary *entry = [entries objectAtIndex:index];
        if ([entry objectForKey:@"up"])
            [self openStorageAt:[entry objectForKey:@"up"]];
        else if ([[entry objectForKey:@"directory"] boolValue])
            [self openStorageAt:[entry objectForKey:@"path"]];
        else
            [self finishWithFreshCopiesOf:[NSArray arrayWithObject:[entry objectForKey:@"path"]]];
    }] retain];
}

#pragma mark files app

// UIDocumentPickerViewController came with ios 8 and multiple selection with 11, looked up at run time, the
// armv7 sdk has neither
- (void)openDocuments {
    Class pickerClass = NSClassFromString(@"UIDocumentPickerViewController");
    SEL initializer = NSSelectorFromString(@"initWithDocumentTypes:inMode:");
    id picker = [pickerClass alloc];
    if (!pickerClass || ![picker respondsToSelector:initializer]) {
        NSLog(@"webkit6: file chooser: the document picker cannot be made on this system");
        [picker release];
        [self finishWithPaths:nil];
        return;
    }
    // the import mode copies the file into the app, so the page reads a file that stays. a picker whose initializer threw is not released, its
    // state is not known
    id made = nil;
    @try {
        made = ((id (*)(id, SEL, NSArray *, NSInteger))(void *)objc_msgSend)(picker, initializer, [NSArray arrayWithObject:@"public.item"], 0);
    } @catch (NSException *exception) {
        W6DocumentPickerRefused = YES;
        NSLog(@"webkit6: file chooser: the document picker refused to start: %@: %@", [exception name], [exception reason]);
        [self finishWithPaths:nil];
        return;
    }
    picker = made;
    [picker setValue:self forKey:@"delegate"];
    _documentsOpenedAt = CFAbsoluteTimeGetCurrent();
    if (_multiple && [picker respondsToSelector:NSSelectorFromString(@"setAllowsMultipleSelection:")])
        [picker setValue:[NSNumber numberWithBool:YES] forKey:@"allowsMultipleSelection"];
    [self presentPicker:[picker autorelease]];
}

- (void)documentPicker:(id)picker didPickDocumentsAtURLs:(NSArray *)urls {
    (void)picker;
    NSMutableArray *paths = [NSMutableArray array];
    for (NSURL *url in urls) {
        if ([url isFileURL])
            [paths addObject:[url path]];
        else
            NSLog(@"webkit6: file chooser: the document picker gave %@, which is not a file", url);
    }
    [self closeEverything];
    [self finishWithFreshCopiesOf:paths];
}

// the single selection of ios 8 to 10
- (void)documentPicker:(id)picker didPickDocumentAtURL:(NSURL *)url {
    [self documentPicker:picker didPickDocumentsAtURLs:url ? [NSArray arrayWithObject:url] : nil];
}

- (void)documentPickerWasCancelled:(id)picker {
    (void)picker;
    NSLog(@"webkit6: file chooser: the document picker was closed without a file after %.1f s", CFAbsoluteTimeGetCurrent() - _documentsOpenedAt);
    [self closeEverything];
    [self showSources];
}
@end
