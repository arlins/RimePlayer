#import "PlayerControlView.h"

@interface PlayerControlView ()
@property (strong, nonatomic) NSSlider *progressBar;
@property (strong, nonatomic) NSTextField *debugLabel1;
@property (strong, nonatomic) NSTextField *debugLabel2;
@property (strong, nonatomic) NSArray<NSArray<NSButton *> *> *buttonRows;
@property (assign, nonatomic) BOOL isUserDragging;
@end

@implementation PlayerControlView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layer.backgroundColor = [[NSColor colorWithWhite:0.1 alpha:0.8] CGColor];
        [self setupSubviews];
    }
    return self;
}

- (void)setupSubviews {
    self.progressBar = [[NSSlider alloc] initWithFrame:NSZeroRect];
    [self.progressBar setSliderType:NSSliderTypeLinear];
    self.progressBar.minValue = 0.0;
    self.progressBar.maxValue = 1.0;
    self.progressBar.doubleValue = 0.0;
    [self.progressBar setTarget:self];
    [self.progressBar setAction:@selector(sliderAction:)];

    [self addSubview:self.progressBar];

    NSArray<NSArray<NSString *> *> *rowTitles = @[
        @[@"Play/Pause", @"-5s", @"+5s", @"Seek 0", @"Seek End", @"Open", @"Close"],
        @[@"Replay",     @"Reopen", @"Reload", @"Speed",  @"Volume",  @"Debug",  @""]
    ];
    
    NSMutableArray *allRows = [NSMutableArray array];
    
    for (NSArray<NSString *> *titles in rowTitles) {
        NSMutableArray *rowButtons = [NSMutableArray array];
        for (NSString *title in titles) {
            NSButton *btn = [[NSButton alloc] initWithFrame:NSZeroRect];
            
            if ([title isEqualToString:@""]) {
                btn.hidden = YES;
            }
            
            NSDictionary *attributes = @{
                NSForegroundColorAttributeName: [NSColor whiteColor],
                NSFontAttributeName: [NSFont systemFontOfSize:9.5 weight:NSFontWeightMedium]
            };
            NSAttributedString *attributedString = [[NSAttributedString alloc] initWithString:title attributes:attributes];
            [btn setAttributedTitle:attributedString];
            
            [btn setButtonType:NSButtonTypeMomentaryPushIn];
            [btn setBezelStyle:NSBezelStyleRounded];
            
            btn.wantsLayer = YES;
            btn.layer.backgroundColor = [[NSColor colorWithWhite:0.2 alpha:0.6] CGColor];
            btn.layer.borderColor = [[NSColor whiteColor] CGColor];
            btn.layer.borderWidth = 1.0;
            btn.layer.cornerRadius = 10.0;
            btn.layer.masksToBounds = YES;
            
            [btn setTarget:self];
            [btn setAction:@selector(buttonClicked:)];
            
            [self addSubview:btn];
            [rowButtons addObject:btn];
        }
        [allRows addObject:rowButtons];
    }
    self.buttonRows = allRows;
    
    self.debugLabel1 = [[NSTextField alloc] initWithFrame:NSZeroRect];
    self.debugLabel1.stringValue = @"";
    self.debugLabel1.alignment = NSTextAlignmentLeft;
    self.debugLabel1.bordered = NO;
    self.debugLabel1.editable = NO;
    self.debugLabel1.drawsBackground = NO;
    self.debugLabel1.textColor = [NSColor whiteColor];
    self.debugLabel1.font = [NSFont monospacedSystemFontOfSize:10.0 weight:NSFontWeightRegular];
    [self addSubview:self.debugLabel1];

    self.debugLabel2 = [[NSTextField alloc] initWithFrame:NSZeroRect];
    self.debugLabel2.stringValue = @"";
    self.debugLabel2.alignment = NSTextAlignmentLeft;
    self.debugLabel2.bordered = NO;
    self.debugLabel2.editable = NO;
    self.debugLabel2.drawsBackground = NO;
    self.debugLabel2.textColor = [NSColor colorWithWhite:0.85 alpha:1.0];
    self.debugLabel2.font = [NSFont monospacedSystemFontOfSize:10.0 weight:NSFontWeightRegular];
    [self addSubview:self.debugLabel2];
    
    [self updateLayoutFrames];
}

- (void)updateLayoutFrames {
    CGFloat totalWidth = NSWidth(self.bounds);
    if (totalWidth <= 0) return;
    
    CGFloat padding = 18.0;
    CGFloat spacingX = 8.0;
    CGFloat fixedBtnWidth = 76.0;
    
    CGFloat progressWidth = totalWidth - (padding * 2);
    self.progressBar.frame = NSMakeRect(padding, NSHeight(self.bounds) - 26, progressWidth, 16);
    
    CGFloat rowHeight = 20;
    CGFloat spacingY = 6.0;
    CGFloat startY = NSHeight(self.bounds) - 52;
    
    for (NSInteger rowIndex = 0; rowIndex < self.buttonRows.count; rowIndex++) {
        NSArray<NSButton *> *rowButtons = self.buttonRows[rowIndex];
        CGFloat currentY = startY - rowIndex * (rowHeight + spacingY);
        
        for (NSInteger colIndex = 0; colIndex < rowButtons.count; colIndex++) {
            NSButton *btn = rowButtons[colIndex];
            CGFloat currentX = padding + colIndex * (fixedBtnWidth + spacingX);
            btn.frame = NSMakeRect(currentX, currentY, fixedBtnWidth, rowHeight);
        }
    }
    
    CGFloat labelWidth = totalWidth - (padding * 2);
    self.debugLabel1.frame = NSMakeRect(padding, 22, labelWidth, 18);
    self.debugLabel2.frame = NSMakeRect(padding, 6, labelWidth, 18);
}

- (void)layout {
    [super layout];
    [self updateLayoutFrames];
}

- (void)sliderAction:(id)sender {
    NSSlider *slider = (NSSlider *)sender;
    NSEvent *currentEvent = [[NSApplication sharedApplication] currentEvent];
    NSEventType type = currentEvent.type;
    
    if (type == NSEventTypeLeftMouseDown) {
        self.isUserDragging = YES;
    } else if (type == NSEventTypeLeftMouseUp) {
        self.isUserDragging = NO;
    } else if (type == NSEventTypeLeftMouseDragged) {
        self.isUserDragging = YES;
    }
    
    if (self.onSeekChanged) {
        self.onSeekChanged(slider.doubleValue, self.isUserDragging);
    }
    
    if (type == NSEventTypeLeftMouseUp) {
        self.isUserDragging = NO;
    }
}

- (void)setProgressValue:(double)progress {
    if (!self.isUserDragging) {
        self.progressBar.doubleValue = fmax(0.0, fmin(1.0, progress));
    }
}

- (void)buttonClicked:(id)sender {
    NSButton *btn = (NSButton *)sender;
    NSString *title = btn.attributedTitle.string;
    if (title.length == 0) return;
    
    if ([title isEqualToString:@"Play/Pause"]) {
        if (self.onPlayPauseTapped) self.onPlayPauseTapped();
    } else if ([title isEqualToString:@"-5s"]) {
        if (self.onSeekBackwardTapped) self.onSeekBackwardTapped();
    } else if ([title isEqualToString:@"+5s"]) {
        if (self.onSeekForwardTapped) self.onSeekForwardTapped();
    } else if ([title isEqualToString:@"Seek 0"]) {
        if (self.onSeekZeroTapped) self.onSeekZeroTapped();
    } else if ([title isEqualToString:@"Seek End"]) {
        if (self.onSeekEndTapped) self.onSeekEndTapped();
    } else if ([title isEqualToString:@"Open"]) {
        if (self.onOpenTapped) self.onOpenTapped();
    } else if ([title isEqualToString:@"Close"]) {
        if (self.onCloseTapped) self.onCloseTapped();
    } else if ([title isEqualToString:@"Replay"]) {
        if (self.onReplayTapped) self.onReplayTapped();
    } else if ([title isEqualToString:@"Reopen"]) {
        if (self.onReopenTapped) self.onReopenTapped();
    } else if ([title isEqualToString:@"Reload"]) {
        if (self.onReloadTapped) self.onReloadTapped();
    } else if ([title isEqualToString:@"Speed"]) {
        if (self.onSpeedTapped) self.onSpeedTapped();
    } else if ([title isEqualToString:@"Volume"]) {
        if (self.onVolumeTapped) self.onVolumeTapped();
    } else if ([title isEqualToString:@"Debug"]) {
        if (self.onDebugTapped) self.onDebugTapped();
    }
}

- (void)showDebugInfo:(NSString *)info {
    if (info) {
        NSArray *lines = [info componentsSeparatedByString:@"\n"];
        if (lines.count > 0) {
            self.debugLabel1.stringValue = lines[0];
        } else {
            self.debugLabel1.stringValue = @"";
        }
        
        if (lines.count > 1) {
            self.debugLabel2.stringValue = lines[1];
        } else {
            self.debugLabel2.stringValue = @"";
        }
    }
}

@end
