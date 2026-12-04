#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@interface PlayerControlView : UIView

@property (nonatomic, copy) void (^onPlayPauseTapped)(void);     // Play/Pause
@property (nonatomic, copy) void (^onSeekBackwardTapped)(void);  // -5s
@property (nonatomic, copy) void (^onSeekForwardTapped)(void);   // +5s
@property (nonatomic, copy) void (^onSeekZeroTapped)(void);      // Seek 0
@property (nonatomic, copy) void (^onSeekEndTapped)(void);       // Seek End
@property (nonatomic, copy) void (^onOpenTapped)(void);         // Open
@property (nonatomic, copy) void (^onCloseTapped)(void);         // Close

@property (nonatomic, copy) void (^onReplayTapped)(void);        // Replay
@property (nonatomic, copy) void (^onReopenTapped)(void);        // Reopen
@property (nonatomic, copy) void (^onReloadTapped)(void);        // Reload
@property (nonatomic, copy) void (^onSpeedTapped)(void);         // Speed
@property (nonatomic, copy) void (^onVolumeTapped)(void);        // Volume
@property (nonatomic, copy) void (^onDebugTapped)(void);         // Debug

@property (nonatomic, copy) void (^onSeekChanged)(double progress, BOOL isTracking);

- (void)showDebugInfo:(NSString *)info;
- (void)setProgressValue:(double)progress;

@end

NS_ASSUME_NONNULL_END
