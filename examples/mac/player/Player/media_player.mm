#import "media_player.h"
#import "video_display_layer.h"
#import "rimeplayer/rm_player.h"
#import "mp_defs.h"

using namespace NAMESPACE_RIME;

// RenderVideoDelegate
@protocol RenderVideoDelegate <NSObject>

@required
- (void)onVideoRenderedFrame:(RmVideoFrame)frame;

@end

// MediaPlaybackBridge
struct MediaPlaybackBridge : public RmPlaybackObserver {
    __unsafe_unretained id<MediaPlaybackDelegate> playback_delegate;
    __unsafe_unretained id<RenderVideoDelegate> render_video_delegate;
    
public:
    MediaPlaybackBridge()
    : playback_delegate(nil) {
    }

    ~MediaPlaybackBridge() {
        playback_delegate = nil;
    }

    void setPlayback(id<MediaPlaybackDelegate> playback) {
        playback_delegate = playback;
    }

    id<MediaPlaybackDelegate> getPlayback() const {
        return playback_delegate;
    }

    void onStreamOpened(RmPlayer* player, RmOpenError error, int code) {
        [playback_delegate onStreamOpened:static_cast<MpOpenError>(error) code:code];
    }

    void onStreamClosed(RmPlayer* player, RmCloseReason reason, int error) {
        [playback_delegate onStreamClosed:static_cast<MpCloseReason>(reason) error:error];
    }

    void onSeekStarted(RmPlayer* player, int64_t pos) {
        [playback_delegate onSeekStarted:pos];
    }

    void onSeekFinished(RmPlayer* player, int64_t pos, bool success) {
        [playback_delegate onSeekFinished:pos success:success];
    }

    void onBufferingStarted(RmPlayer* player) {
        [playback_delegate onBufferingStarted];
    }

    void onBufferingFinished(RmPlayer* player, bool success) {
        [playback_delegate onBufferingFinished:success];
    }

    void onBufferingProgress(RmPlayer* player, int percent) {
        [playback_delegate onBufferingProgress:percent];
    }

    void onPlayStateChanged(RmPlayer* player, bool paused) {
        [playback_delegate onPlayStateChanged:paused];
    }

    void onPositionChanged(RmPlayer* player, int64_t pos, int64_t duration) {
        [playback_delegate onPositionChanged:pos duration:duration];
    }

    void onPlaybackFinished(RmPlayer* player) {
        [playback_delegate onPlaybackFinished];
    }

    void onPlaybackWarning(RmPlayer* player, RmWarningType code) {
        [playback_delegate onPlaybackWarning:static_cast<MpWarningType>(code)];
    }

    void onVideoRenderedFrame(RmPlayer* player, RmVideoFrame frame) {
        [render_video_delegate onVideoRenderedFrame:frame];
    }
};

// MediaPlayer
@interface MediaPlayer () <MediaPlaybackDelegate, RenderVideoDelegate> {
    RmPlayer* _corePlayer;
    MediaPlaybackBridge* _bridge;
}

@property (nonatomic, strong) VideoDisplayLayer* videoDisplayLayer;
@property (nonatomic, assign) int64_t last_buffering_percent;
@property (nonatomic, assign) int64_t open_time;
@property (nonatomic, assign) bool first_frame_arrived;
@property (nonatomic, assign) bool need_flush_layer;
@property (nonatomic, assign) RmVideoFrame last_video_frame;

@end

@implementation MediaPlayer

- (instancetype)init {
    self = [super init];
    if (self) {
        self.last_buffering_percent = 0;
        self.open_time = 0;
        self.first_frame_arrived = false;
        self.need_flush_layer = false;
        
        self.hardwareRendering = YES;
        self.clearDisplayLayerWhenClosed = YES;
        self.videoDisplayLayer = [[VideoDisplayLayer alloc] init];
        
        _bridge = new MediaPlaybackBridge();
        _bridge->playback_delegate = self;
        _bridge->render_video_delegate = self;
        
        _corePlayer = new RmPlayer();
        _corePlayer->addObserver(_bridge);
    }
    return self;
}

- (void)dealloc {
    if (_corePlayer) {
        _corePlayer->close();
        if (_bridge) {
            _corePlayer->removeObserver(_bridge);
        }
        delete _corePlayer;
        _corePlayer = nullptr;
    }
    if (_bridge) {
        delete _bridge;
        _bridge = nullptr;
    }
}

- (CALayer*)videoLayer {
    if (self.videoDisplayLayer) {
        return self.videoDisplayLayer.layer;
    }
    return nil;
}

#pragma mark - Public Control APIs

- (void)open:(NSString*)url autoPlay:(BOOL)autoPlay {
    [self open:url autoPlay:autoPlay seekPos:0];
}

- (void)open:(NSString*)url autoPlay:(BOOL)autoPlay seekPos:(int64_t)seekPos {
    if (!url) {
        return;
    }
    
    self.url = url;
    self.autoPlay = autoPlay;
    
    self.open_time = now_time_ms();
    
    RmPlaybackOptions opts;
    opts.setUrl([url UTF8String]);
    opts.setAutoPlay(autoPlay);
    opts.setSeekPos(seekPos);
    
#ifdef RM_OS_iOS_SIMULATOR
    // Only software decoding is available
    // on the iOS simulator.
    self.hardwareRendering = NO;
#endif
    
    if (self.hardwareRendering) {
        opts.setDecoderType(RM_DECODE_TYPE_HARDWARE);
        opts.setFrameType(RM_FRAME_TYPE_GPU_Texture);
    } else {
        opts.setDecoderType(RM_DECODE_TYPE_SOFTWARE);
        opts.setFrameType(RM_FRAME_TYPE_CPU_BGRA32);
    }
    
    _corePlayer->open(opts);
}

- (void)reopen {
    [self close];
    [self open:self.url autoPlay:true];
}

- (void)reload {
    int64_t pos = self.playbackTime;
    bool playing = self.isPlaying;
    [self close];
    [self open:self.url autoPlay:playing seekPos:pos];
}

- (void)close {
    _corePlayer->close();
}

- (void)play {
    _corePlayer->play();
}

- (void)pause {
    _corePlayer->pause();
}

- (void)togglePlayPause {
    if (_corePlayer->isPlaying()) {
        [self pause];
    } else {
        [self play];
    }
}

- (void)suspend {
    _corePlayer->suspend();
}

- (void)resume {
    _corePlayer->resume();
}

- (void)seek:(int64_t)posUs {
    _corePlayer->seek(posUs);
}

- (void)seekToOffset:(int64_t)offset {
    _corePlayer->seekToOffset(offset);
}

- (int64_t)playbackTime {
    return _corePlayer->getCurrentPlaybackTime();
}

- (int64_t)duration {
    return _corePlayer->getDuration();
}

- (BOOL)isPlaying {
    return _corePlayer->isPlaying();
}

- (BOOL)isOpened {
    return _corePlayer->isOpened();
}

- (BOOL)isSuspended {
    return _corePlayer->isSuspended();
}

- (void)setSpeed:(int)speed {
    _corePlayer->setSpeed(speed);
}

- (int)speed {
    return _corePlayer->getSpeed();
}

- (void)setVolume:(int)volume {
    _corePlayer->setVolume(volume);
}

- (int)volume {
    return _corePlayer->getVolume();
}

- (CGSize)videoSize {
    return CGSizeMake(_corePlayer->getVideoWidth(), _corePlayer->getVideoHeight());
}

- (void)flushDisplayLayer {
    [self.videoDisplayLayer flush];
}

- (void)renderLastFrame {
    MP_LOG(@"renderLastFrame, last_video_frame = %d", !self.last_video_frame.empty());
    if (!self.last_video_frame.empty()) {
        [self renderVideoFrame:self.last_video_frame];
    }
}

- (void)rebuildVideoDecoder {
    self.need_flush_layer = true;
    _corePlayer->rebuildVideoDecoder();
}

- (NSString*)getDebugRuntimeInfo {
    std::string str;
    str.resize(1024 * 1024);
    _corePlayer->getDebugRuntimeInfo(const_cast<char*>(str.data()), str.size());
    
    return [[NSString alloc] initWithUTF8String:str.data()];
}

- (NSString *)getDebugFrameInfo {
    std::string info = format_str("fpts = %.3f, current = %.3f, duration = %.3f, buffering = %d%%, size = %dx%d",
                                      us2sec(self.last_video_frame.pts()), us2sec(_corePlayer->getCurrentPlaybackTime()),
                                      us2sec(_corePlayer->getDuration()), self.last_buffering_percent,
                                  _corePlayer->getVideoWidth(), _corePlayer->getVideoHeight());

    auto* fmt = av_get_pix_fmt_name(self.last_video_frame.format());
    info += format_str("\nav_fmt = %s, frame = %s, decoder = %s, speed = %.2fx, volume = %d%%",
                       fmt ? fmt : "unknown",
                       frameTypeString(_corePlayer->getFrameType()),
                       decoderTypeString(_corePlayer->getDecodeType()),
                       speed_scale_i2d(_corePlayer->getSpeed()),
                       _corePlayer->getVolume()
                       );
    
    return [[NSString alloc] initWithUTF8String:info.data()];
}

#pragma mark - MediaPlaybackDelegate

- (void)onStreamOpened:(MpOpenError)error code:(int)code {
    if (self.playbackDelegate) {
        [self.playbackDelegate onStreamOpened:error code:code];
    }
    if (error == MP_OPEN_ERROR_NONE) {
        self.need_flush_layer = true;
    }
}

- (void)onStreamClosed:(MpCloseReason)reason error:(int)error {
    self.open_time = now_time_ms();
    self.last_video_frame = RmVideoFrame();
    
    if (self.clearDisplayLayerWhenClosed) {
        [self flushDisplayLayer];
    }
    
    if (self.playbackDelegate) {
        [self.playbackDelegate onStreamClosed:reason error:error];
    }
}

- (void)onSeekStarted:(int64_t)pos {
    self.need_flush_layer = true;
    if (self.playbackDelegate) {
        [self.playbackDelegate onSeekStarted:pos];
    }
}

- (void)onSeekFinished:(int64_t)pos success:(bool)success {
    if (self.playbackDelegate) {
        [self.playbackDelegate onSeekFinished:pos success:success];
    }
}

- (void)onBufferingStarted {
    self.last_buffering_percent = 0;
    if (self.playbackDelegate) {
        [self.playbackDelegate onBufferingStarted];
    }
}

- (void)onBufferingFinished:(bool)success {
    self.last_buffering_percent = 100;
    if (self.playbackDelegate) {
        [self.playbackDelegate onBufferingFinished:success];
    }
}

- (void)onBufferingProgress:(int)percent {
    self.last_buffering_percent = percent;
    if (self.playbackDelegate) {
        [self.playbackDelegate onBufferingProgress:percent];
    }
}

- (void)onPlayStateChanged:(bool)paused {
    if (self.playbackDelegate) {
        [self.playbackDelegate onPlayStateChanged:paused];
    }
}

- (void)onPositionChanged:(int64_t)pos duration:(int64_t)duration {
    if (self.playbackDelegate) {
        [self.playbackDelegate onPositionChanged:pos duration:duration];
    }
}

- (void)onPlaybackFinished {
    if (self.playbackDelegate) {
        [self.playbackDelegate onPlaybackFinished];
    }
}

- (void)onPlaybackWarning:(MpWarningType)type {
    if (self.playbackDelegate) {
        [self.playbackDelegate onPlaybackWarning:type];
    }
}

- (void)onVideoFrameRendered {
    // use onVideoRenderedFrame
}

#pragma mark - RenderVideoDelegate

- (void)onVideoRenderedFrame:(RmVideoFrame)frame {
    if (!self.first_frame_arrived) {
        MP_LOG(@"[MPLAYER] firt frame arrived, cost = %lld ms", us2ms(now_time_ms() - self.open_time));
        self.first_frame_arrived = true;
    }
    
    if (self.need_flush_layer) {
        [self flushDisplayLayer];
        self.need_flush_layer = false;
    }
    
    self.last_video_frame = frame;
    [self renderVideoFrame:frame];
    frame.release(); // Release frame ASAP.
    
    if (self.playbackDelegate) {
        [self.playbackDelegate onVideoFrameRendered];
    }
}

- (void)renderVideoFrame:(RmVideoFrame)frame {
    if (frame.empty()) {
        return;
    }
    
    if (frame.is_hw_darwin_frame()) {
        // GPU rendering (VideoToolbox CVPixelBufferRef)
        CVPixelBufferRef pixelBuffer = frame.darwin_pixel_buffer();
        if (pixelBuffer) {
            [self.videoDisplayLayer renderPixelBuffer:pixelBuffer
                                           ptsUs:frame.pts()
                                      durationUs:frame.duration()];
        }
    } else if (frame.format() == AV_PIX_FMT_BGRA) {
        // CPU rendering (BGRA32)
        [self.videoDisplayLayer renderBGRA32Buffer:(const uint8_t*)frame.buffer()
                                        width:frame.width()
                                       height:frame.height()
                                  bytesPerRow:frame.linesize(0)
                                        ptsUs:frame.pts()
                                   durationUs:frame.duration()];
    }
}

@end
