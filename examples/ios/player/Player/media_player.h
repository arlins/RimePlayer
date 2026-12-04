#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import "media_playback_delegate.h"

NS_ASSUME_NONNULL_BEGIN

@interface MediaPlayer : NSObject

@property (nonatomic, weak) id<MediaPlaybackDelegate> playbackDelegate;
@property (nonatomic, readonly, nullable) CALayer *videoLayer;
@property (nonatomic, readonly) int64_t playbackTime;
@property (nonatomic, readonly) int64_t duration;
@property (nonatomic, readonly) CGSize videoSize;
@property (nonatomic, readonly) BOOL isPlaying;
@property (nonatomic, readonly) BOOL isOpened;
@property (nonatomic, readonly) BOOL isSuspended;

@property (nonatomic, strong) NSString* url;
@property (nonatomic, assign) BOOL hardwareRendering;
@property (nonatomic, assign) BOOL autoPlay;
@property (nonatomic, assign) int speed;
@property (nonatomic, assign) int volume;
@property (nonatomic, assign) BOOL clearDisplayLayerWhenClosed;

- (void)open:(NSString*)url autoPlay:(BOOL)autoPlay;
- (void)open:(NSString*)url autoPlay:(BOOL)autoPlay seekPos:(int64_t)seekPos;
- (void)reopen;
- (void)reload;
- (void)close;
- (void)play;
- (void)pause;
- (void)togglePlayPause;
- (void)seek:(int64_t)posUs;
- (void)seekToOffset:(int64_t)offset;

- (void)suspend;
- (void)resume;

- (void)flushDisplayLayer;
- (void)renderLastFrame;
- (void)rebuildVideoDecoder;

- (NSString*)getDebugRuntimeInfo;
- (NSString*)getDebugFrameInfo;

@end

NS_ASSUME_NONNULL_END
