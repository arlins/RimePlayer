#import <Foundation/Foundation.h>
#import <cstdint>

// MpOpenError
typedef NS_ENUM(NSInteger, MpOpenError) {
    MP_OPEN_ERROR_NONE = 0,
    MP_OPEN_ERROR_STREAM_OPEN_FAILED,
    MP_OPEN_ERROR_INVALID_VIDEO_STREAM,
    MP_OPEN_ERROR_VIDEO_DECODER_INIT_FAILED,
    MP_OPEN_ERROR_VIDEO_RENDERER_INIT_FAILED,
    MP_OPEN_ERROR_INVALID_AUDIO_STREAM,
    MP_OPEN_ERROR_AUDIO_DECODER_INIT_FAILED,
    MP_OPEN_ERROR_AUDIO_RENDERER_INIT_FAILED,
    MP_OPEN_ERROR_CLOSED,
};

// MpWarningType
typedef NS_ENUM(NSInteger, MpWarningType) {
    MP_WARNING_NONE
};

// MpCloseReason
typedef NS_ENUM(NSInteger, MpCloseReason) {
    MP_CLOSE_REASON_USER_ABORT,
    MP_CLOSE_REASON_OPEN_FAILED,
    MP_CLOSE_REASON_READ_STREAM_ERROR,
    MP_CLOSE_REASON_REOPEN, // Reopen and seek to pos 0
    MP_CLOSE_REASON_RELOAD, // Reopen and seek to current pos
    MP_CLOSE_REASON_AUDIO_DECODE_ERROR,
    MP_CLOSE_REASON_VIDEO_DECODE_ERROR
};


// MediaPlaybackDelegate
@protocol MediaPlaybackDelegate <NSObject>

@required
- (void)onStreamOpened:(MpOpenError)error code:(int)code;
- (void)onStreamClosed:(MpCloseReason)reason error:(int)error;
- (void)onSeekStarted:(int64_t)pos;
- (void)onSeekFinished:(int64_t)pos success:(bool)success;
- (void)onBufferingStarted;
- (void)onBufferingFinished:(bool)success;
- (void)onBufferingProgress:(int)percent;
- (void)onPlayStateChanged:(bool)paused;
- (void)onPositionChanged:(int64_t)pos duration:(int64_t)duration;
- (void)onPlaybackFinished;
- (void)onPlaybackWarning:(MpWarningType)code;
- (void)onVideoFrameRendered;

@end
