/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file defines the types used internally by the player.
 *******************************************************************/

#pragma once
#include <mutex>
#include <map>
#include <memory>
#include <string>
#include <algorithm>
#include <functional>
#include "rm_foundation.h"
#include "rm_defs.h"
#include "rm_types_public.h"


#ifdef RM_OS_ANDROID
#include "rm_utils_android.h"
#endif

// =====================================
// Internal types
// =====================================

NAMESPACE_RIME_BEGIN

// RmBufferType
enum RmBufferType {
    RM_BUFFERTYPE_NORMAL = 0x00,
    RM_BUFFERTYPE_SEEK,
    RM_BUFFERTYPE_CATCHUP,
    RM_BUFFERTYPE_EOF,
    RM_BUFFERTYPE_UNKNOWN = 0xFF
};

// RmMediaType
enum RmMediaType {
    RM_MEDIATYPE_VIDEO,
    RM_MEDIATYPE_AUDIO
};

// ColorTransferType
enum ColorTransferType {
    ColorTransferTypeSDR,
    ColorTransferTypePQ,   // HDR10 / ST 2084
    ColorTransferTypeHLG,  // HLG / ARIB STD-B67
};

// RmStreamState
enum RmStreamState {
    RM_STREAM_OPENING,
    RM_STREAM_OPENED,
    RM_STREAM_CLOSING,
    RM_STREAM_CLOSED
};

// RmFrame
struct RmFrame {
    int64_t pts = 0;
    int64_t duration = 0;
    void* userdata = nullptr;
};

// RmAudioSpec
struct RmAudioSpec {
    int sample_rate = 44100;
    int channels = 2;
    AVSampleFormat sample_fmt = AV_SAMPLE_FMT_S16;
};

struct RmCloseError {
    RmCloseReason reason;
    int error_code;

    RmCloseError(RmCloseReason r, int code)
        : reason(r), error_code(code) {
    }
};

using RmVoidCallback = RmFunctor<void()>;
using RmBoolCallback = RmFunctor<bool()>;
using RmDecoderSeekDoneCallback = RmFunctor<void(RmMediaType, int64_t, bool)>;
using RmClosePipelineCallback = RmFunctor<void(uint64_t, RmCloseError)>;

struct RmAudioStream {
    int stream_idx;
    AVRational time_base;
    int sample_rate;
    int channels;
    AVSampleFormat format;
    enum AVMediaType codec_type;
    enum AVCodecID   codec_id;
    uint32_t  codec_tag;
    int64_t bit_rate;
    int block_align;
    int frame_size;

    int64_t duration;
    int64_t start_time;
    AVRational avg_frame_rate;

    RmAudioStream() {
        reset();
    }

    ~RmAudioStream() {
    }

    void reset() {
        stream_idx = -1;
        time_base = AVRational{ 1, 1000 };
        sample_rate = 0;
        channels = 0;
        format = AV_SAMPLE_FMT_NONE;
        codec_type = AVMEDIA_TYPE_AUDIO;
        codec_id = AV_CODEC_ID_NONE;
        codec_tag = 0;
        bit_rate = 0;
        block_align = 0;
        frame_size = 0;

        duration = 0;
        start_time = 0;
        avg_frame_rate = AVRational{ 0,1 };
    }

    void from_avstream(const AVStream* stream) {
        if (!stream || !stream->codecpar) {
            return;
        }

        stream_idx = stream->index;
        time_base = stream->time_base;
        duration = stream->duration;
        start_time = stream->start_time;
        avg_frame_rate = stream->avg_frame_rate;

        const AVCodecParameters* par = stream->codecpar;
        codec_type = par->codec_type;
        codec_id = par->codec_id;
        codec_tag = par->codec_tag;
        bit_rate = par->bit_rate;
        sample_rate = par->sample_rate;
        channels = par->ch_layout.nb_channels > 0 ? par->ch_layout.nb_channels : par->channels;
        format = (AVSampleFormat)par->format;
        block_align = par->block_align;
        frame_size = par->frame_size;
    }

    bool isSame(const RmAudioStream& other) const {
        return codec_id == other.codec_id &&
            sample_rate == other.sample_rate &&
            channels == other.channels &&
            format == other.format;
    }
};

struct RmVideoStream {
    int stream_idx;
    AVRational time_base;
    int width;
    int height;
    AVPixelFormat format;
    enum AVMediaType codec_type;
    enum AVCodecID codec_id;
    uint32_t codec_tag;
    int64_t bit_rate;
    AVRational sample_aspect_ratio;
    AVRational framerate;
    
    enum AVFieldOrder field_order;
    enum AVColorSpace color_space;
    enum AVColorRange color_range;
    enum AVColorTransferCharacteristic color_trc;
    enum AVColorPrimaries color_primaries;

    int64_t duration;
    int64_t start_time;
    AVRational avg_frame_rate;

    RmVideoStream() {
        reset();
    }

    void reset() {
        stream_idx = -1;
        time_base = AVRational{ 1, 1000 };
        width = 0;
        height = 0;
        format = AV_PIX_FMT_NONE;
        codec_type = AVMEDIA_TYPE_VIDEO;
        codec_id = AV_CODEC_ID_NONE;
        
        codec_tag = 0;
        bit_rate = 0;
        sample_aspect_ratio = AVRational{ 0, 1 };
        framerate = AVRational{ 0, 1 };
        field_order = AV_FIELD_UNKNOWN;
        color_space = AVCOL_SPC_UNSPECIFIED;
        color_range = AVCOL_RANGE_UNSPECIFIED;
        color_trc = AVCOL_TRC_UNSPECIFIED;
        color_primaries = AVCOL_PRI_UNSPECIFIED;

        duration = 0;
        start_time = 0;
        avg_frame_rate = AVRational{ 0,1 };
    }

    void from_avstream(const AVStream* stream) {
        if (!stream || !stream->codecpar) {
            return;
        }

        stream_idx = stream->index;
        time_base = stream->time_base;

        duration = stream->duration;
        start_time = stream->start_time;
        avg_frame_rate = stream->avg_frame_rate;

        const AVCodecParameters* par = stream->codecpar;
        codec_type = par->codec_type;
        codec_id = par->codec_id;
        codec_tag = par->codec_tag;
        bit_rate = par->bit_rate;
        width = par->width;
        height = par->height;
        format = (AVPixelFormat)par->format;
        sample_aspect_ratio = par->sample_aspect_ratio;
        framerate = par->framerate;

        field_order = par->field_order;
        color_space = par->color_space;
        color_range = par->color_range;
        color_trc = par->color_trc;
        color_primaries = par->color_primaries;
    }

    bool isSame(const RmVideoStream& other) const {
        return codec_id == other.codec_id &&
            width == other.width &&
            height == other.height &&
            format == other.format;
    }
};

struct RmRuntimeConfig {
    int64_t seek_catchup_min_time;
    
    RmRuntimeConfig() {
        reset();
    }

    void reset() {
        seek_catchup_min_time = 60*1000;
    }
};

// RmStreamInfo
struct RmStreamInfo {
    int64_t duration;
    int64_t start_time;
    int64_t bit_rate;
    unsigned int stream_count;
    int video_stream_idx;
    int audio_stream_idx;
    bool io_seekable;

    RmAudioStream audio;
    RmVideoStream video;
    RmRuntimeConfig runtime_cfg;

    RmStreamInfo() {
        reset();
    }

    void reset() {
        start_time = AV_NOPTS_VALUE;
        duration = 0;
        bit_rate = 0;
        stream_count = 0;
        video_stream_idx = -1;
        audio_stream_idx = -1;
        io_seekable = true;

        audio.reset();
        video.reset();
        runtime_cfg.reset();
    }

    bool hasVideo() const {
        return (video_stream_idx >= 0 
            && video.time_base.num != 0 
            && video.time_base.den != 0);
    }

    bool hasAudio() const {
        return (audio_stream_idx >= 0 
            && audio.time_base.num != 0 
            && audio.time_base.den != 0);
    }

    bool hasMedia() {
        return hasVideo() || hasAudio();
    }
};

using RmStreamOpenedCallback = std::function<void(RmOpenError error, int code)>;
using RmStreamClosedCallback = std::function<void(RmCloseError error)>;
using RmPlayStateChangedCallback = std::function<void(bool paused)>;
using RmPositionChangedCallback = std::function<void(int64_t pos, int64_t duration)>;
using RmBufferingStartedCallback = std::function<void()>;
using RmBufferingFinishedCallback = std::function<void(bool success)>;
using RmBufferingProgressCallback = std::function<void(int percent)>;
using RmSeekStartedCallback = std::function<void(int64_t pos)>;
using RmSeekFinishedCallback = std::function<void(int64_t pos, bool success)>;
using RmVideoRenderedFrameCallback = std::function<void(RmVideoFrame frame)>;
using RmPlaybackFinishedCallback = std::function<void()>;
using RmPlaybackWarningCallback = std::function<void(RmWarningType w)>;

struct RmPlaybackEventHandler {
    RmStreamOpenedCallback stream_opened_cb;
    RmStreamClosedCallback stream_closed_cb;
    RmPlayStateChangedCallback play_state_changed_cb;
    
    RmBufferingStartedCallback buffering_started_cb;
    RmBufferingFinishedCallback buffering_finished_cb;
    RmBufferingProgressCallback buffering_progress_cb;

    RmSeekStartedCallback seek_started_cb;
    RmSeekFinishedCallback seek_finished_cb;

    RmVideoRenderedFrameCallback video_rendered_frame_cb;
    RmPlaybackFinishedCallback playback_finished_cb;
    RmPositionChangedCallback position_changed_cb;
    RmPlaybackWarningCallback  playback_warning_cb;
};

// RmPlatformOptions
struct RmPlatformOptions {
#ifdef RM_OS_WIN
    LUID target_d3d11_device_luid{ 0, 0 };
#endif

#ifdef RM_OS_ANDROID
    jobject android_surface = nullptr;
#endif

public:
    RmPlatformOptions() = default;

    RmPlatformOptions(const RmPlatformOptions& other) {
        copyFrom(other);
    }

    RmPlatformOptions& operator=(const RmPlatformOptions& other) {
        if (this != &other) {
            copyFrom(other);
        }
        return *this;
    }

    RmPlatformOptions(RmPlatformOptions&& other) {
        moveFrom(std::move(other));
    }

    RmPlatformOptions& operator=(RmPlatformOptions&& other) {
        if (this != &other) {
            moveFrom(std::move(other));
        }
        return *this;
    }

    ~RmPlatformOptions() {
#ifdef RM_OS_ANDROID
        releaseCurrentSurface();
#endif
    }

#ifdef RM_OS_ANDROID
    void setAndroidSurface(jobject surface) {
        jobject new_surface = nullptr;
        if (surface != nullptr) {
            new_surface = acquireGlobalObjectRef(surface);
        }

        releaseCurrentSurface();
        android_surface = new_surface;
    }
#endif

private:
#ifdef RM_OS_ANDROID
    void releaseCurrentSurface() {
        releaseGlobalObjectRef(android_surface);
        android_surface = nullptr;
    }
#endif

    void copyFrom(const RmPlatformOptions& other) {
#ifdef RM_OS_WIN
        target_d3d11_device_luid = other.target_d3d11_device_luid;
#endif

#ifdef RM_OS_ANDROID
        releaseCurrentSurface();

        if (other.android_surface) {
            android_surface = acquireGlobalObjectRef(other.android_surface);
        }
#endif
    }

    void moveFrom(RmPlatformOptions&& other) {
#ifdef RM_OS_WIN
        target_d3d11_device_luid = other.target_d3d11_device_luid;
        other.target_d3d11_device_luid = LUID{ 0, 0 };
#endif

#ifdef RM_OS_ANDROID
        releaseCurrentSurface();
        android_surface = other.android_surface;

        other.android_surface = nullptr;
#endif
    }
};

// RmOpenOptions
struct RmOpenOptions {
    std::string url = "";
    std::string format = "";

    bool auto_play = true;
    bool auto_reconnect = true;
    int64_t seek_pos = -1;
 
    RmFrameType frame_type = RM_DEFAULT_SOFTWARE_FRAME_TYPE;
    RmDecodeType decoder_type = RM_DECODE_TYPE_SOFTWARE;
    RmPlatformOptions platform_opts;

    // FFmpeg opts
    std::map<std::string, std::string> ff_open_input_opts = {
        { "stimeout", "3000000" }, /* Socket Connection timeout: 3s */
        { "rw_timeout", "5000000" } /* TCP send/recv timeout: 5s */
    };

    std::map<std::string, std::string> ff_open_audio_opts;
    std::map<std::string, std::string> ff_open_video_opts;

public:
    RmOpenOptions() = default;
    RmOpenOptions(const RmOpenOptions& other) = default;
    RmOpenOptions& operator=(const RmOpenOptions& other) = default;
    RmOpenOptions(RmOpenOptions&& other) = default;
    RmOpenOptions& operator=(RmOpenOptions&& other) = default;
    ~RmOpenOptions() = default;
};

// RmOpenParams
struct RmOpenParams {
    int64_t start_time{ 0 };
    uint64_t session_id{ 0 };
    RmOpenOptions opts;
};

// RmPipeline
class RmPipeline {
public:
    RmPipeline() = default;
    virtual ~RmPipeline() = default;

    RmPipeline(const RmPipeline&) = delete;
    RmPipeline& operator=(const RmPipeline&) = delete;

    bool isActive() { return m_active.load(); }
    bool isRunning() { return m_running.load(); }
    bool isOpened() { return m_opened.load(); }
    bool isPaused() { return m_paused.load(); }
    bool isSuspended() { return m_suspended.load(); }

    void setClosePipelineCallback(RmClosePipelineCallback cb) {
        m_close_pipeline_cb = std::move(cb);
    }

    void setShowDebugInfoCallback(RmVoidCallback cb) {
        m_show_debug_info_cb = std::move(cb);
    }

protected:
    void resetBaseParams() {
        m_active = false;
        m_running = false;
        m_opened = false;
        m_paused = false;
        m_suspended = false;
        m_session_id = 0;
    }

protected:
    RmPlaybackEventHandler* m_event_handler;
    RmClosePipelineCallback m_close_pipeline_cb;
    RmVoidCallback m_show_debug_info_cb;

    std::atomic<bool> m_active{ false };
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_opened{ false };
    std::atomic<bool> m_paused{ false };
    std::atomic<bool> m_suspended{ false };
    std::atomic<uint64_t> m_session_id{ 0 };
};

NAMESPACE_RIME_END