#import "PlayerControlView.h"

@interface PlayerControlView ()
@property (strong, nonatomic) UISlider *progressBar;
@property (strong, nonatomic) UILabel *debugLabel1;
@property (strong, nonatomic) UILabel *debugLabel2;
@property (strong, nonatomic) NSArray<NSArray<UIButton *> *> *buttonRows;
@end

@implementation PlayerControlView

- (instancetype)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.backgroundColor = [[UIColor blackColor] colorWithAlphaComponent:0.6];
        [self setupSubviews];
    }
    return self;
}

- (void)setupSubviews {
    self.progressBar = [[UISlider alloc] initWithFrame:CGRectZero];
    self.progressBar.minimumValue = 0.0;
    self.progressBar.maximumValue = 1.0;
    self.progressBar.value = 0.0;
    [self.progressBar addTarget:self action:@selector(sliderTouchDown:) forControlEvents:UIControlEventTouchDown];
    [self.progressBar addTarget:self action:@selector(sliderValueChanged:) forControlEvents:UIControlEventValueChanged];
    [self.progressBar addTarget:self action:@selector(sliderTouchUp:) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside];
    [self addSubview:self.progressBar];

    NSArray<NSArray<NSString *> *> *rowTitles = @[
        @[@"Play/Pause", @"-5s", @"+5s", @"Seek 0", @"Seek End", @"Open", @"Close"],
        @[@"Replay",     @"Reopen", @"Reload", @"Speed",  @"Volume",  @"Debug",  @""]
    ];
    
    NSMutableArray *allRows = [NSMutableArray array];
    
    for (NSArray<NSString *> *titles in rowTitles) {
        NSMutableArray *rowButtons = [NSMutableArray array];
        for (NSString *title in titles) {
            UIButton *btn = [UIButton buttonWithType:UIButtonTypeSystem];
            
            if ([title isEqualToString:@""]) {
                btn.hidden = YES;
            }
            
            [btn setTitle:title forState:UIControlStateNormal];
            [btn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            btn.titleLabel.font = [UIFont systemFontOfSize:9.5 weight:UIFontWeightMedium];
            
            btn.backgroundColor = [[UIColor whiteColor] colorWithAlphaComponent:0.2];
            btn.layer.borderColor = [UIColor whiteColor].CGColor;
            btn.layer.borderWidth = 1.0;
            btn.layer.cornerRadius = 10.0;
            btn.clipsToBounds = YES;
            
            [btn addTarget:self action:@selector(buttonClicked:) forControlEvents:UIControlEventTouchUpInside];
            
            [self addSubview:btn];
            [rowButtons addObject:btn];
        }
        [allRows addObject:rowButtons];
    }
    self.buttonRows = allRows;
    
    self.debugLabel1 = [[UILabel alloc] initWithFrame:CGRectZero];
    self.debugLabel1.text = @"";
    self.debugLabel1.textAlignment = NSTextAlignmentLeft;
    self.debugLabel1.textColor = [UIColor whiteColor];
    self.debugLabel1.font = [UIFont monospacedSystemFontOfSize:10.0 weight:UIFontWeightRegular];
    [self addSubview:self.debugLabel1];

    self.debugLabel2 = [[UILabel alloc] initWithFrame:CGRectZero];
    self.debugLabel2.text = @"";
    self.debugLabel2.textAlignment = NSTextAlignmentLeft;
    self.debugLabel2.textColor = [UIColor colorWithWhite:0.85 alpha:1.0];
    self.debugLabel2.font = [UIFont monospacedSystemFontOfSize:10.0 weight:UIFontWeightRegular];
    [self addSubview:self.debugLabel2];
    
    [self updateLayoutFrames];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    [self updateLayoutFrames];
}

- (void)updateLayoutFrames {
    CGFloat totalWidth = CGRectGetWidth(self.bounds);
    if (totalWidth <= 0) return;
    
    CGFloat padding = 40.0;
    CGFloat spacingX = 8.0;
    CGFloat fixedBtnWidth = 76.0;
    
    CGFloat progressWidth = totalWidth - (padding * 2);
    self.progressBar.frame = CGRectMake(padding, 10, progressWidth, 20);
    
    CGFloat rowHeight = 24;
    CGFloat spacingY = 6.0;
    CGFloat startY = 38;
    
    for (NSInteger rowIndex = 0; rowIndex < self.buttonRows.count; rowIndex++) {
        NSArray<UIButton *> *rowButtons = self.buttonRows[rowIndex];
        CGFloat currentY = startY + rowIndex * (rowHeight + spacingY);
        
        for (NSInteger colIndex = 0; colIndex < rowButtons.count; colIndex++) {
            UIButton *btn = rowButtons[colIndex];
            CGFloat currentX = padding + colIndex * (fixedBtnWidth + spacingX);
            btn.frame = CGRectMake(currentX, currentY, fixedBtnWidth, rowHeight);
        }
    }
    
    CGFloat labelWidth = totalWidth - (padding * 2);
    CGFloat labelY = startY + self.buttonRows.count * (rowHeight + spacingY) + 4;
    self.debugLabel1.frame = CGRectMake(padding, labelY, labelWidth, 18);
    self.debugLabel2.frame = CGRectMake(padding, labelY + 18, labelWidth, 18);
}

- (void)sliderTouchDown:(id)sender {
    if (self.onSeekChanged) {
        self.onSeekChanged(self.progressBar.value, YES);
    }
}

- (void)sliderValueChanged:(id)sender {
    if (self.onSeekChanged) {
        self.onSeekChanged(self.progressBar.value, YES);
    }
}

- (void)sliderTouchUp:(id)sender {
    if (self.onSeekChanged) {
        self.onSeekChanged(self.progressBar.value, NO);
    }
}

- (void)setProgressValue:(double)progress {
    if (!self.progressBar.isTracking) {
        self.progressBar.value = fmax(0.0, fmin(1.0, progress));
    }
}

- (void)buttonClicked:(id)sender {
    UIButton *btn = (UIButton *)sender;
    NSString *title = [btn titleForState:UIControlStateNormal];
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
            self.debugLabel1.text = lines[0];
        } else {
            self.debugLabel1.text = @"";
        }
        
        if (lines.count > 1) {
            self.debugLabel2.text = lines[1];
        } else {
            self.debugLabel2.text = @"";
        }
    }
}

@end
