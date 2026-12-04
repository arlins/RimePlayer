#import "ViewController.h"
#import "media_player.h"
#import "MacUtils.h"
#import "PlayerControlView.h"

#define TEST_LOG(fmt, ...) NSLog(@"[RM] [VC] " fmt, ##__VA_ARGS__)
#define kControlHeight 136

@interface ViewController() <MediaPlaybackDelegate>

@property (strong) MediaPlayer* mediaPlayer;
@property (strong) PlayerControlView* controlView;

@end

@implementation ViewController

- (void)dealloc {
    [self.mediaPlayer close];
}

- (NSString*) getStreamURL {
    const char* TEST_URLS1[] = {
        /*00*/"/Users/arlin/Downloads/res/moon2.mp4",
        /*01*/"/Users/arlin/Downloads/res/moon-10s.mp4",
        /*02*/"/Users/arlin/Downloads/res/moon-10s-mono.mp4",
        /*03*/"/Users/arlin/Downloads/res/moon-10s-noaudio.mp4",
        /*04*/"/Users/arlin/Downloads/res/moon-10s-stereo.wav",
        /*05*/"/Users/arlin/Downloads/res/moon-20s.mp4",
        /*06*/"/Users/arlin/Downloads/res/moon-20s-noaudio.mp4",
        /*07*/"/Users/arlin/Downloads/res/moon-30s.mp4",
        /*08*/"/Users/arlin/Downloads/res/sync_test_1min.mp4",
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
    
    return [[NSString alloc] initWithUTF8String:TEST_URLS1[5]];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    
    self.view.wantsLayer = YES;
    
    // Create MediaPlayer
    self.mediaPlayer = [[MediaPlayer alloc] init];
    self.mediaPlayer.hardwareRendering = YES;
    self.mediaPlayer.playbackDelegate = self;
    self.mediaPlayer.videoLayer.frame = self.view.bounds;
    self.mediaPlayer.videoLayer.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    self.mediaPlayer.videoLayer.backgroundColor = [NSColor blackColor].CGColor;
    [self.view.layer addSublayer:self.mediaPlayer.videoLayer];

    // Create PlayerControlView
    NSRect controlRect = NSMakeRect(0, 0, NSWidth(self.view.bounds), kControlHeight);
    self.controlView = [[PlayerControlView alloc] initWithFrame:controlRect];
    self.controlView.autoresizingMask = NSViewWidthSizable | NSViewMinYMargin;
    [self.view addSubview:self.controlView];
    [self setupControlCallbacks];
    
    [self.mediaPlayer open:[self getStreamURL] autoPlay:YES];
}

- (void)viewDidLayout {
    [super viewDidLayout];
    self.controlView.frame = NSMakeRect(0, 0, NSWidth(self.view.bounds), kControlHeight);
}

- (void)mouseUp:(NSEvent *)event {
    [super mouseUp:event];
    
    BOOL isFadingOut = (self.controlView.alphaValue > 0.5);
    if (!isFadingOut) {
        self.controlView.hidden = NO;
        self.controlView.alphaValue = 0.0;
    }
    
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *context) {
        context.duration = 0.2;
        self.controlView.animator.alphaValue = isFadingOut ? 0.0 : 1.0;
    } completionHandler:^{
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
    
    // Speed: 1.0x -> 2.0x -> 0.5x
    self.controlView.onSpeedTapped = ^{
        int currentSpeed = weakSelf.mediaPlayer.speed;
        if (currentSpeed == 1000) weakSelf.mediaPlayer.speed = 2000;
        else if (currentSpeed == 2000) weakSelf.mediaPlayer.speed = 500;
        else weakSelf.mediaPlayer.speed = 1000;
    };
    
    // Volume: 100% -> 50% -> 0%
    self.controlView.onVolumeTapped = ^{
        int currentVol = weakSelf.mediaPlayer.volume;
        if (currentVol > 50) weakSelf.mediaPlayer.volume = 50;
        else if (currentVol > 0) weakSelf.mediaPlayer.volume = 0;
        else weakSelf.mediaPlayer.volume = 100;
    };
    
    self.controlView.onSeekChanged = ^(double progress, BOOL isTracking) {
        if (!isTracking) {
            int64_t pos = weakSelf.mediaPlayer.duration*progress;
            [weakSelf.mediaPlayer seek:pos];
        }
    };
    
    self.controlView.onDebugTapped = ^{
        TEST_LOG(@"[DebugRuntimeInfo] \n%@\n", [weakSelf.mediaPlayer getDebugRuntimeInfo]);
    };
}

- (void)updateProgress {
    if (self.mediaPlayer.duration > 0) {
        double progress = self.mediaPlayer.playbackTime / double(self.mediaPlayer.duration);
        [self.controlView setProgressValue:progress];
    }
}

#pragma mark - MediaPlaybackDelegate

- (void)onStreamOpened:(MpOpenError)error code:(int)code {
    TEST_LOG(@"onStreamOpened: error=%d, code = %d", (int)error, code);
    bool success = (error == MP_OPEN_ERROR_NONE);

    if (success
        && self.mediaPlayer.videoSize.width > 0
        && self.mediaPlayer.videoSize.height > 0) {
        [MacUtils resizeMainWindow:self.mediaPlayer.videoSize.width height:self.mediaPlayer.videoSize.height center:NO];
    }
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
