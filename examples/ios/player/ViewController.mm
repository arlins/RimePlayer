#import "ViewController.h"
#import "media_player.h"
#import "PlayerControlView.h"

#define TEST_LOG(fmt, ...) NSLog(@"[RM] [VC] " fmt, ##__VA_ARGS__)
#define kControlHeight 150

@interface ViewController() <MediaPlaybackDelegate>

@property (nonatomic, strong) MediaPlayer* mediaPlayer;
@property (nonatomic, strong) PlayerControlView* controlView;
@property (nonatomic, assign) BOOL should_rebuild_video_decoder;
@property (nonatomic, assign) BOOL should_render_last_frame;

@end

@implementation ViewController

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [self.mediaPlayer close];
}

- (NSString*) getStreamURL {
    const char* TEST_URLS1[] = {
        /*00*/"moon2.mp4",
        /*01*/"moon-10s.mp4",
        /*02*/"moon-10s-mono.mp4",
        /*03*/"moon-10s-noaudio.mp4",
        /*04*/"moon-10s-stereo.wav",
        /*05*/"moon-20s.mp4",
        /*06*/"moon-20s-noaudio.mp4",
        /*07*/"moon-30s.mp4",
        /*08*/"sync_test_1min.mp4",
    };
    const char* TEST_URLS2[] = {
        /*00*/"rtmp://127.0.0.1:1935/live/test", // rtmp
        /*01*/"rtmp://liteavapp.qcloud.com/live/liteavdemoplayerstreamid",
        /*02*/"http://192.168.31.187/moon-20s.mp4", // mp4
        /*03*/"http://127.0.0.1/moon-20s-noaudio.mp4",
        /*04*/"https://vjs.zencdn.net/v/oceans.mp4",
        /*05*/"http://devimages.apple.com/iphone/samples/bipbop/gear3/prog_index.m3u8", // m3u8
        /*06*/"https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_adv_example_hevc/master.m3u8",
        /*07*/"https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_adv_example_hevc/v5/prog_index.m3u8",
    };
    
    NSString *fileName = [NSString stringWithUTF8String:TEST_URLS1[5]];
    NSString *fullPath = fileName;
    if (![fileName containsString:@"://"]) { // Local files
        fullPath = [[NSBundle mainBundle] pathForResource:[fileName stringByDeletingPathExtension]
                                                   ofType:[fileName pathExtension]];
    }
    
    return fullPath;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    
    self.should_rebuild_video_decoder = NO;
    self.view.backgroundColor = [UIColor blackColor];
    
    // Create MediaPlayer
    self.mediaPlayer = [[MediaPlayer alloc] init];
    self.mediaPlayer.hardwareRendering = YES;
    self.mediaPlayer.clearDisplayLayerWhenClosed = YES;
    self.mediaPlayer.playbackDelegate = self;
    self.mediaPlayer.videoLayer.frame = self.view.bounds;
    self.mediaPlayer.videoLayer.backgroundColor = [UIColor blackColor].CGColor;
    [self.view.layer addSublayer:self.mediaPlayer.videoLayer];
    
    // Create PlayerControlView
    CGRect controlRect = CGRectMake(0, CGRectGetHeight(self.view.bounds) - kControlHeight, CGRectGetWidth(self.view.bounds), kControlHeight);
    self.controlView = [[PlayerControlView alloc] initWithFrame:controlRect];
    self.controlView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleTopMargin;
    [self.view addSubview:self.controlView];
    [self setupControlCallbacks];
    
    // Add tap gesture to toggle controls visibility
    UITapGestureRecognizer *tapGesture = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(handleViewTap:)];
    [self.view addGestureRecognizer:tapGesture];
    
    // Notifications
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(applicationWillResignActiveNotification)
                                                 name:UIApplicationWillResignActiveNotification
                                               object:nil];
    
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(applicationDidEnterBackground)
                                                 name:UIApplicationDidEnterBackgroundNotification
                                               object:nil];
    
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(applicationWillEnterForeground)
                                                 name:UIApplicationWillEnterForegroundNotification
                                               object:nil];
    
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(applicationDidBecomeActiveNotification)
                                                 name:UIApplicationDidBecomeActiveNotification
                                               object:nil];
    
    // Open stream
    [self.mediaPlayer open:[self getStreamURL] autoPlay:YES];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    self.mediaPlayer.videoLayer.frame = self.view.bounds;
}

- (void)applicationWillResignActiveNotification {
    TEST_LOG(@"applicationWillResignActiveNotification");
    [self.mediaPlayer suspend];
}

- (void)applicationDidEnterBackground {
    TEST_LOG(@"applicationDidEnterBackground");
    self.should_render_last_frame = YES;
    
    // Only hardward rendering needs to rebuid the decoder
    if (self.mediaPlayer.hardwareRendering) {
        self.should_rebuild_video_decoder = YES;
    }
}

- (void)applicationWillEnterForeground {
    TEST_LOG(@"applicationWillEnterForeground");
    if (self.should_render_last_frame) {
        [self.mediaPlayer renderLastFrame];
    }
    
    if (self.should_rebuild_video_decoder) {
        self.should_rebuild_video_decoder = NO;
        [self.mediaPlayer rebuildVideoDecoder];
    }
}

- (void)applicationDidBecomeActiveNotification {
    TEST_LOG(@"applicationDidBecomeActiveNotification");
    [self.mediaPlayer resume];
    
    // Rendering the last frame at this point might fail.
    if (self.should_render_last_frame) {
        self.should_render_last_frame = NO;
        [self.mediaPlayer renderLastFrame];
    }
}

- (void)handleViewTap:(UITapGestureRecognizer *)gesture {
    BOOL isFadingOut = (self.controlView.alpha > 0.5);
    if (!isFadingOut) {
        self.controlView.hidden = NO;
        self.controlView.alpha = 0.0;
    }
    
    [UIView animateWithDuration:0.2 animations:^{
        self.controlView.alpha = isFadingOut ? 0.0 : 1.0;
    } completion:^(BOOL finished) {
        if (isFadingOut) {
            self.controlView.hidden = YES;
        }
    }];
}

- (void)setupControlCallbacks {
    __weak ViewController* weakSelf = self;
    
    self.controlView.onPlayPauseTapped = ^{
        [weakSelf.mediaPlayer togglePlayPause];
    };
    
    self.controlView.onSeekBackwardTapped = ^{
        [weakSelf.mediaPlayer seekToOffset:-5000000];
    };
    
    self.controlView.onSeekForwardTapped = ^{
        [weakSelf.mediaPlayer seekToOffset:5000000];
    };
    
    self.controlView.onSeekZeroTapped = ^{
        [weakSelf.mediaPlayer seek:0];
    };
    
    self.controlView.onSeekEndTapped = ^{
        [weakSelf.mediaPlayer seek:weakSelf.mediaPlayer.duration];
    };
    
    self.controlView.onOpenTapped = ^{
        [weakSelf.mediaPlayer open:[weakSelf getStreamURL] autoPlay:true];
    };
    
    self.controlView.onCloseTapped = ^{
        [weakSelf.mediaPlayer close];
    };
    
    self.controlView.onReplayTapped = ^{
        [weakSelf.mediaPlayer seek:0];
        [weakSelf.mediaPlayer play];
    };
    
    self.controlView.onReopenTapped = ^{
        [weakSelf.mediaPlayer reopen];
    };
    
    self.controlView.onReloadTapped = ^{
        [weakSelf.mediaPlayer reload];
    };
    
    self.controlView.onSpeedTapped = ^{
        int currentSpeed = weakSelf.mediaPlayer.speed;
        if (currentSpeed == 1000) weakSelf.mediaPlayer.speed = 2000;
        else if (currentSpeed == 2000) weakSelf.mediaPlayer.speed = 500;
        else weakSelf.mediaPlayer.speed = 1000;
    };
    
    self.controlView.onVolumeTapped = ^{
        int currentVol = weakSelf.mediaPlayer.volume;
        if (currentVol > 50) weakSelf.mediaPlayer.volume = 50;
        else if (currentVol > 0) weakSelf.mediaPlayer.volume = 0;
        else weakSelf.mediaPlayer.volume = 100;
    };
    
    self.controlView.onSeekChanged = ^(double progress, BOOL isTracking) {
        if (!isTracking) {
            int64_t pos = weakSelf.mediaPlayer.duration * progress;
            [weakSelf.mediaPlayer seek:pos];
        }
    };
    
    self.controlView.onDebugTapped = ^{
        TEST_LOG(@"[DebugRuntimeInfo] \n%@\n", [weakSelf.mediaPlayer getDebugRuntimeInfo]);
    };
}

- (void)updateProgress {
    if (self.mediaPlayer.duration > 0) {
        double progress = (double)self.mediaPlayer.playbackTime / (double)self.mediaPlayer.duration;
        [self.controlView setProgressValue:progress];
    }
}

#pragma mark - MediaPlaybackDelegate

- (void)onStreamOpened:(MpOpenError)error code:(int)code {
    TEST_LOG(@"onStreamOpened: error=%d, code = %d", (int)error, code);
    bool success = (error == MP_OPEN_ERROR_NONE);
    
    if (!success) {
        NSString *err = [NSString stringWithFormat:@"Open failed, error = %d, code = %d", (int)error, code];
        [self.controlView showDebugInfo:err];
    }
}

- (void)onStreamClosed:(MpCloseReason)reason error:(int)error {
    TEST_LOG(@"onStreamClosed: reason = %ld, error = %d", (long)reason, error);
}

- (void)onSeekStarted:(int64_t)pos {
    TEST_LOG(@"onSeekStarted");
    [self updateProgress];
}

- (void)onSeekFinished:(int64_t)pos success:(bool)success {
    TEST_LOG(@"onSeekFinished, pos = %lld, success = %d", pos, success);
    [self updateProgress];
}

- (void)onBufferingStarted {
    TEST_LOG(@"onBufferingStarted");
}

- (void)onBufferingFinished:(bool)success {
    TEST_LOG(@"onBufferingFinished: success = %d", success);
}

- (void)onBufferingProgress:(int)percent {
    TEST_LOG(@"onBufferingProgress: percent = %d", percent);
    [self.controlView showDebugInfo:[self.mediaPlayer getDebugFrameInfo]];
}

- (void)onPlayStateChanged:(bool)paused {
    TEST_LOG(@"onPlayStateChanged: paused = %d", paused);
}

- (void)onPositionChanged:(int64_t)pos duration:(int64_t)duration {
    [self.controlView showDebugInfo:[self.mediaPlayer getDebugFrameInfo]];
    [self updateProgress];
}

- (void)onPlaybackFinished {
    TEST_LOG(@"onPlaybackFinished");
}

- (void)onPlaybackWarning:(MpWarningType)type {
    TEST_LOG(@"onPlaybackWarning, type = %ld", (long)type);
}

- (void)onVideoFrameRendered {
    [self.controlView showDebugInfo:[self.mediaPlayer getDebugFrameInfo]];
}

@end
