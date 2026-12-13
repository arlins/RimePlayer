/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements utility functions related to audio and video.
 *******************************************************************/

#pragma once
#include <functional>
#include <algorithm>
#include <type_traits>
#include <atomic>
#include "rm_foundation.h"
#include "rm_types.h"
#include "rm_object_pool.h"

NAMESPACE_RIME_BEGIN

inline int32_t speed_scale_d2i(double speed) {
    return static_cast<int32_t>(std::round(speed * RM_SPEED_UNIT));
}

inline double speed_scale_i2d(int32_t speed) {
    return static_cast<double>(speed) / double(RM_SPEED_UNIT);
}

inline int32_t speed_clamp(int32_t speed) {
    if (speed < RM_MIN_SPEED) {
        return RM_MIN_SPEED;
    }
    if (speed > RM_MAX_SPEED) {
        return RM_MAX_SPEED;
    }
    return speed;
}

inline AVPixelFormat frameTypeToPixFormat(RmFrameType frame_type) {
    if (frame_type == RM_FRAME_TYPE_CPU_YUV420P) { return AV_PIX_FMT_YUV420P; }
    if (frame_type == RM_FRAME_TYPE_CPU_BGR24) { return AV_PIX_FMT_BGR24; }
    if (frame_type == RM_FRAME_TYPE_CPU_BGRA32) { return AV_PIX_FMT_BGRA; }
    if (frame_type == RM_FRAME_TYPE_CPU_RGBA32) { return AV_PIX_FMT_RGBA; }
    if (frame_type == RM_FRAME_TYPE_CPU_ARGB32) { return AV_PIX_FMT_ARGB; }
    return AV_PIX_FMT_NONE;
}

inline RmFrameType pixFormatToFrameType(AVPixelFormat pix_fmt) {
    if (pix_fmt == AV_PIX_FMT_YUV420P) { return RM_FRAME_TYPE_CPU_YUV420P; }
    if (pix_fmt == AV_PIX_FMT_BGR24) { return RM_FRAME_TYPE_CPU_BGR24; }
    if (pix_fmt == AV_PIX_FMT_BGRA) { return RM_FRAME_TYPE_CPU_BGRA32; }
    if (pix_fmt == AV_PIX_FMT_RGBA) { return RM_FRAME_TYPE_CPU_RGBA32; }
    if (pix_fmt == AV_PIX_FMT_ARGB) { return RM_FRAME_TYPE_CPU_ARGB32; }
    return RM_FRAME_TYPE_NONE;
}

inline const char* decoderTypeString(RmDecodeType type) {
    if (type == RM_DECODE_TYPE_SOFTWARE) return "Software";
    if (type == RM_DECODE_TYPE_HARDWARE) return "Hardware";
    return unknown_enum_str(type);
}

inline const char* frameTypeString(RmFrameType type) {
    if (type == RM_FRAME_TYPE_CPU_YUV420P) return "CPU_YUV420P";
    if (type == RM_FRAME_TYPE_CPU_BGR24) return "CPU_BGR24";
    if (type == RM_FRAME_TYPE_CPU_BGRA32) return "CPU_BGRA32";
    if (type == RM_FRAME_TYPE_CPU_RGBA32) return "CPU_RGBA32";
    if (type == RM_FRAME_TYPE_CPU_ARGB32) return "CPU_ARGB32";
    if (type == RM_FRAME_TYPE_GPU_Texture) return "GPU_Texture";
    return unknown_enum_str(type);
}

inline const char* streamStateString(RmStreamState s) {
    if (s == RM_STREAM_OPENING) return "Opening";
    if (s == RM_STREAM_OPENED) return "Opened";
    if (s == RM_STREAM_CLOSING) return "Closing";
    if (s == RM_STREAM_CLOSED) return "Closed";
    return unknown_enum_str(s);
}

inline const char* mediaTypeString(RmMediaType type) {
    if (type == RM_MEDIATYPE_AUDIO) return "Audio";
    if (type == RM_MEDIATYPE_VIDEO) return "Video";
    return unknown_enum_str(type);
}

inline const char* warningTypeString(RmWarningType type) {
    if (type == RM_WARNING_NONE) return "No warning";
    return unknown_enum_str(type);
}

inline const char* openErrorString(RmOpenError err) {
    if (err == RM_OPEN_ERROR_NONE) return "No error";
    if (err == RM_OPEN_ERROR_INVALID_PARAMS) return "Invalid params";
    if (err == RM_OPEN_ERROR_STREAM_OPEN_FAILED) return "Failed to open stream";
    if (err == RM_OPEN_ERROR_INVALID_VIDEO_STREAM) return "Video stream is invalid";
    if (err == RM_OPEN_ERROR_VIDEO_DECODER_INIT_FAILED) return "Failed to init video decoder";
    if (err == RM_OPEN_ERROR_VIDEO_RENDERER_INIT_FAILED) return "Failed to init video renderer";
    if (err == RM_OPEN_ERROR_INVALID_AUDIO_STREAM) return "Audio stream is invalid";
    if (err == RM_OPEN_ERROR_AUDIO_DECODER_INIT_FAILED) return "Failed to init audio decoder";
    if (err == RM_OPEN_ERROR_AUDIO_RENDERER_INIT_FAILED) return "Failed to init audio renderer";
    if (err == RM_OPEN_ERROR_CLOSED_DURING_OPEN) return "Closed during open";
    return unknown_enum_str(err);
}

inline const char* closeReasonString(RmCloseReason r) {
    if (r == RM_CLOSE_REASON_USER_ABORT) return "Closed by user";
    if (r == RM_CLOSE_REASON_OPEN_FAILED) return "Failed to open stream";
    if (r == RM_CLOSE_REASON_READ_STREAM_ERROR) return "Read stream fatal error";
    if (r == RM_CLOSE_REASON_NETWORK_ERROR) return "Network error";
    if (r == RM_CLOSE_REASON_AUDIO_DECODE_ERROR) return "Audio decoder fatal error";
    if (r == RM_CLOSE_REASON_VIDEO_DECODE_ERROR) return "Video decoder fatal error";
    if (r == RM_CLOSE_REASON_REBUILD_VIDEO_DECODE_ERROR) return "Rebuild video decoder fatal error";
    return unknown_enum_str(r);
}

inline const char* pictureTypeString(AVPictureType type) {
    if (type == AV_PICTURE_TYPE_NONE) return "Undefined";
    if (type == AV_PICTURE_TYPE_I) return "I";
    if (type == AV_PICTURE_TYPE_P) return "P";
    if (type == AV_PICTURE_TYPE_B) return "B";
    if (type == AV_PICTURE_TYPE_S) return "S";
    if (type == AV_PICTURE_TYPE_SI) return "SI";
    if (type == AV_PICTURE_TYPE_SP) return "SP";
    if (type == AV_PICTURE_TYPE_BI) return "BI";
    return unknown_enum_str(type);
}

inline AVPacket* allocPlaceholderPacket(RmAVPacketPool* pool, int stream_idx, RmBufferType type) {
    AVPacket* pkt = pool->acquire();
    pkt->stream_index = stream_idx;
    pkt->opaque = reinterpret_cast<void*>(static_cast<intptr_t>(type));

    return pkt;
}

inline void setPacketType(AVPacket* pkt, RmBufferType type) {
    if (pkt) {
        pkt->opaque = reinterpret_cast<void*>(static_cast<intptr_t>(type));
    }
}

inline RmBufferType getPacketType(AVPacket* pkt) {
    if (pkt == nullptr) {
        return RM_BUFFERTYPE_UNKNOWN;
    }

    return static_cast<RmBufferType>(reinterpret_cast<intptr_t>(pkt->opaque));
}

inline bool isPlaceholderPacket(AVPacket* pkt) {
    if (pkt == nullptr) {
        return false;
    }

    RmBufferType type = getPacketType(pkt);
    if (type == RM_BUFFERTYPE_SEEK
        || type == RM_BUFFERTYPE_CATCHUP
        || type == RM_BUFFERTYPE_EOF) {
        return true;
    }

    return false;
}

inline AVFrame* allocPlaceholderFrame(RmAVFramePool* pool, RmBufferType type) {
    AVFrame* frame = pool->acquire();
    frame->opaque = reinterpret_cast<void*>(static_cast<intptr_t>(type));

    return frame;
}

inline void setFrameType(AVFrame* frame, RmBufferType type) {
    if (frame) {
        frame->opaque = reinterpret_cast<void*>(static_cast<intptr_t>(type));
    }
}

inline RmBufferType getFrameType(AVFrame* frame) {
    if (frame == nullptr) {
        return RM_BUFFERTYPE_UNKNOWN;
    }

    return static_cast<RmBufferType>(reinterpret_cast<intptr_t>(frame->opaque));
}

inline RmBufferType opaqueToBufferType(void* opaque) {
    return static_cast<RmBufferType>(reinterpret_cast<intptr_t>(opaque));
}

inline void* bufferTypeToOpaque(RmBufferType type) {
    return reinterpret_cast<void*>(static_cast<intptr_t>(type));
}

inline bool isTimebaseValid(AVRational time_base) {
    return time_base.num > 0 && time_base.den > 0;
}

inline bool isStreamValid(AVStream* stream) {
    if (stream == nullptr) {
        return false;
    }

    bool valid = stream->index >= 0;
    valid = valid && isTimebaseValid(stream->time_base);
    valid = valid && stream->codecpar != nullptr;

    return valid;
}

inline bool isStreamSeekable(const RmStreamInfo& stream_info) {
    if (!stream_info.hasAudio() && !stream_info.hasVideo()) {
        return false;
    }
    if (!stream_info.io_seekable) {
        return false;
    }
    if (stream_info.duration == AV_NOPTS_VALUE || stream_info.duration <= 0) {
        return false;
    }

    return true;
}

inline bool isOpenOptionValid(const RmOpenOptions& opts) {
    if (opts.url.empty()) {
        return false;
    }

#ifdef RM_OS_WIN
    if (opts.decoder_type == RM_DECODE_TYPE_HARDWARE
        && opts.platform_opts.target_d3d11_device_luid.LowPart == 0
        && opts.platform_opts.target_d3d11_device_luid.HighPart == 0) {
        return false;
    }
#endif

#ifdef RM_OS_ANDROID
    if (opts.decoder_type == RM_DECODE_TYPE_HARDWARE ) {
        if (getGlobalJavaVM() == nullptr || opts.platform_opts.android_surface == nullptr) {
            return false;
        }
    }
#endif

    return true;
}

inline bool isReadFrameNetworkError(int ret) {
    if (ret == AVERROR(ETIMEDOUT)
        || ret == AVERROR(EIO)
        || ret == AVERROR(ENETDOWN)
        || ret == AVERROR(ENETUNREACH)
        || ret == AVERROR(EHOSTUNREACH)
        || ret == AVERROR(ECONNRESET)
        || ret == AVERROR(ECONNABORTED)
        || ret == AVERROR(ENETRESET)
        || ret == AVERROR(EPIPE)) {
        return true;
    }

#ifdef RM_OS_WIN
    // Windows win-sock error code
    if (ret == -10050      // WSAENETDOWN
        || ret == -10051   // WSAENETUNREACH
        || ret == -10052   // WSAENETRESET
        || ret == -10053   // WSAECONNABORTED
        || ret == -10054   // WSAECONNRESET
        || ret == -10060   // WSAETIMEDOUT
        || ret == -10065)  // WSAEHOSTUNREACH
    {
        return true;
    }
#endif

    return false;
}

inline bool isReadFrameFatalError(int ret) {
    if (ret == AVERROR(ENOMEM)) {
        return true;
    }
    return false;
}

inline bool isSendPacketFatalError(int ret) {
    if (ret == AVERROR(EINVAL)
        || ret == AVERROR(ENOMEM)
        || ret == AVERROR(ENODEV)) {
        return true;
    }

    return false;
}

inline bool isReceiveFrameFatalError(int ret) {
    if (ret == AVERROR(ENOMEM)
        || ret == AVERROR_INVALIDDATA
        || ret == AVERROR(EINVAL) ) {
        return true;
    }

    return false;
}

inline bool isHwTransferDataFatalError(int ret) {
    if (ret == AVERROR(ENOMEM) || ret == AVERROR_EXTERNAL) {
        return true;
    }
    return false;
}

inline bool isRealTimeStream(const char* url) {
    if (!url) {
        return false;
    }

    std::string str_url(url);
    std::transform(str_url.begin(), str_url.end(), str_url.begin(), ::tolower);

    if (str_url.find("rtmp://") == 0
        || str_url.find("rtmps://") == 0
        || str_url.find("rtsp://") == 0
        || str_url.find("rtsps://") == 0
        || str_url.find("srt://") == 0
        || str_url.find("rist://") == 0
        || str_url.find("udp://") == 0
        || str_url.find("rtp://") == 0
        || str_url.find("webrtc://") == 0 
        || str_url.find(".flv") != std::string::npos) {
        return true;
    }

    return false;
}

inline const AVInputFormat* getAVInputFormat(const char* fmt) {
    if (!fmt || fmt[0] == '\0') {
        return nullptr;
    }

    std::string format_str(fmt);
    std::transform(format_str.begin(), format_str.end(), format_str.begin(), ::tolower);

    if (format_str == "flv") {
        return av_find_input_format("flv");
    } else if (format_str == "mp4" || format_str == "mov") {
        // "mov" demuxer for MP4/MOV/M4A
        return av_find_input_format("mov"); 
    } else if (format_str == "ts" || format_str == "mpegts") {
        return av_find_input_format("mpegts");
    } else if (format_str == "mkv" || format_str == "matroska") {
        return av_find_input_format("matroska");
    } else if (format_str == "rtsp") {
        return av_find_input_format("rtsp");
    } else if (format_str == "rtmp") {
        // FLV demuxer for RTMP
        return av_find_input_format("flv");
    } else if (format_str == "hls" || format_str == "m3u8") {
        return av_find_input_format("hls");
    } else if (format_str == "avi") {
        return av_find_input_format("avi");
    } else if (format_str == "mp3") {
        return av_find_input_format("mp3");
    } else if (format_str == "aac") {
        return av_find_input_format("aac");
    }

    return av_find_input_format(fmt);
}

inline std::string avError(int code) {
    char err[AV_ERROR_MAX_STRING_SIZE] = { 0 }; 
    av_strerror(code, err, sizeof(err));

    return std::string(err);
}

inline int64_t getFramePts(AVFrame* frame) {
    if (frame == nullptr) {
        return AV_NOPTS_VALUE;
    }

    int64_t pts = AV_NOPTS_VALUE;
    if (frame->best_effort_timestamp != AV_NOPTS_VALUE) {
        pts = av_rescale_q(frame->best_effort_timestamp, frame->time_base, RM_TIME_BASE_Q_US);
    } else if (frame->pts != AV_NOPTS_VALUE) {
        pts = av_rescale_q(frame->pts, frame->time_base, RM_TIME_BASE_Q_US);
    } else if (frame->pkt_dts != AV_NOPTS_VALUE) {
        pts = av_rescale_q(frame->pkt_dts, frame->time_base, RM_TIME_BASE_Q_US);
    }

    return pts;
}

inline int64_t getFrameDuration(AVFrame* frame) {
    if (frame == nullptr) {
        return 0;
    }

    int64_t duration = av_rescale_q(frame->duration, frame->time_base, RM_TIME_BASE_Q_US);
    if (duration <= 0 && frame->sample_rate > 0) {
        duration = (static_cast<int64_t>(frame->nb_samples) * RM_TIME_BASE_US) / frame->sample_rate;
    }

    return duration;
}

inline void copyChannelLayout(const AVChannelLayout& src, AVChannelLayout& dst) {
    if (src.nb_channels > 0 && src.nb_channels <= 32 && src.order != AV_CHANNEL_ORDER_UNSPEC) {
        if (av_channel_layout_copy(&dst, &src) < 0) {
            av_channel_layout_default(&dst, RM_CHANNEL_STEREO);
        }
    } else {
        int ch = (src.nb_channels > 0 && src.nb_channels <= 32) ? src.nb_channels : RM_CHANNEL_STEREO;
        av_channel_layout_default(&dst, ch);
    }
}

inline RmAudioSpec audioSpecFromCodecContext(const AVCodecContext* codec_ctx) {
    RmAudioSpec spec;

    if (codec_ctx) {
        spec.sample_rate = codec_ctx->sample_rate;
        spec.sample_fmt = codec_ctx->sample_fmt;
        spec.channels = codec_ctx->channels;
    }
    
    return spec;
}

inline ColorTransferType getStreamColorTransfer(const RmVideoStream& video) {
    if (video.color_trc == AVCOL_TRC_SMPTE2084) {
        return ColorTransferTypePQ;
    }
    if (video.color_trc == AVCOL_TRC_ARIB_STD_B67) {
        return ColorTransferTypeHLG;
    }
    return ColorTransferTypeSDR;
}

inline bool isHdrVideoStream(const RmVideoStream& video) {
    return getStreamColorTransfer(video) != ColorTransferTypeSDR;
}

inline bool isHdrStreamInfo(const RmStreamInfo& info) {
    if (!info.hasVideo()) {
        return false;
    }
    return isHdrVideoStream(info.video);
}

inline ColorTransferType getFrameColorTransferType(const AVFrame* frame) {
    if (!frame) {
        return ColorTransferTypeSDR;
    }

    if (frame->color_trc == AVCOL_TRC_SMPTE2084) {
        return ColorTransferTypePQ;
    }
    if (frame->color_trc == AVCOL_TRC_ARIB_STD_B67) {
        return ColorTransferTypeHLG;
    }

    if (frame->color_trc == AVCOL_TRC_UNSPECIFIED) {
        if (av_frame_get_side_data(frame, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA) ||
            av_frame_get_side_data(frame, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL) ||
            av_frame_get_side_data(frame, AV_FRAME_DATA_DYNAMIC_HDR_PLUS) ||
            av_frame_get_side_data(frame, AV_FRAME_DATA_DOVI_METADATA)) {
            return ColorTransferTypePQ;
        }
    }

    return ColorTransferTypeSDR;
}

inline bool isHdrFrame(const AVFrame* frame) {
    return getFrameColorTransferType(frame) != ColorTransferTypeSDR;
}

inline bool isVideoResolution1080P(int w, int h) {
    // 8K: 7680 * 4320
    // 4K: 3840 * 2160
    // 2K: 2560 * 1440
    // 1080P: 1920 * 1080

    return w >= 1920 && h >= 1080;
}

inline bool isVideoResolution2K(int w, int h) {
    return w >= 2560 && h >= 1440;
}

inline bool isVideoResolution4K(int w, int h) {
    return w >= 3840 && h >= 2160;
}

inline bool isVideoResolution8K(int w, int h) {
    return w >= 7680 && h >= 4320;
}

inline size_t calcVideoPacketQueueSize(const RmStreamInfo& stream_info) {
    int width = stream_info.video.width;
    if (width <= 0) {
        return RM_DEFAULT_VIDEO_PACKET_QUEUE_SIZE;
    }

    if (width >= 3840) {
        return 20;
    }
    return 40;
}

inline size_t calcAudioPacketQueueSize(const RmStreamInfo& stream_info) {
    return RM_DEFAULT_AUDIO_PACKET_QUEUE_SIZE;
}

inline size_t calcVideoFrameQueueSize() {
    return RM_DEFAULT_VIDEO_FRAME_QUEUE_SIZE;
}

inline size_t calcAudioBufferSize(const RmAudioSpec& audio_spec, double seconds) {
    int sample_rate = audio_spec.sample_rate > 0 ? audio_spec.sample_rate : 44100;
    int channels = audio_spec.channels > 0 ? audio_spec.channels : 2;

    int bytes_per_sample = 2;
    if (audio_spec.sample_fmt != AV_SAMPLE_FMT_NONE) {
        bytes_per_sample = av_get_bytes_per_sample(audio_spec.sample_fmt);
    }

    int64_t max_byte_size = static_cast<int64_t>(int64_t(sample_rate) * channels * bytes_per_sample * seconds);
    return static_cast<size_t>(std::max<int64_t>(256 * 1024, std::min<int64_t>(2 * 1024 * 1024, max_byte_size)));
}

inline int64_t calcSingleFrameDuration(const RmStreamInfo& stream_info, RmMediaType type) {
    if (type == RM_MEDIATYPE_VIDEO) {
        if (stream_info.video.framerate.den > 0 && stream_info.video.framerate.num > 0) {
            double frame_duration_us = (static_cast<double>(stream_info.video.framerate.den) /
                stream_info.video.framerate.num) * 1000000.0;
            int64_t duration = static_cast<int64_t>(frame_duration_us);
            if (duration > 0) {
                return duration;
            }
        }

        return RM_DEFAULT_VIDEO_FRAME_DURATION;
    }

    if (type == RM_MEDIATYPE_AUDIO) {
        if (stream_info.audio.sample_rate > 0 && stream_info.audio.frame_size > 0) {
            double frame_duration_us = (static_cast<double>(stream_info.audio.frame_size) /
                stream_info.audio.sample_rate) * 1000000.0;
            int64_t duration = static_cast<int64_t>(frame_duration_us);
            if (duration > 0) {
                return duration;
            }
        }

        return RM_DEFAULT_AUDIO_FRAME_DURATION;
    }

    return 40000LL;
}

inline bool transferHwFrameToCpuFrame(const RmVideoFrame& hw_frame, RmVideoFrame& out_cpu_frame) {
    out_cpu_frame.release();

    if (hw_frame.empty()
        || !hw_frame.is_hw_frame()
        || hw_frame.avframe() == nullptr
        || hw_frame.avframe()->hw_frames_ctx == nullptr
        || hw_frame.avframe()->width <= 0
        || hw_frame.avframe()->height <= 0) {
        RM_LOGERROR("[RMPLAYER] Failed to transfer hw frame, frame is empty, invalid or not hw frame\n");
        return false;
    }

    AVFrame* raw_src = hw_frame.avframe();

    AVFrame* cpu_src = av_frame_alloc();
    if (!cpu_src) {
        RM_LOGERROR("[RMPLAYER] Failed to transfer hw frame, alloc cpu_src error\n");
        return false;
    }

    // Download frame from GPU to CPU
    int ret = av_hwframe_transfer_data(cpu_src, raw_src, 0);
    if (ret < 0) {
        RM_LOGERROR("[RMPLAYER] Failed to transfer hw frame, av_hwframe_transfer_data error %d(%s)\n",
            ret, avError(ret).c_str());
        av_frame_free(&cpu_src);
        return false;
    }
    av_frame_copy_props(cpu_src, raw_src);

    // Alloc and init dst frame
    AVFrame* cpu_dst = av_frame_alloc();
    if (!cpu_dst) {
        RM_LOGERROR("[RMPLAYER] Failed to transfer hw frame, alloc cpu_dst error\n");
        av_frame_free(&cpu_src);
        return false;
    }

    AVPixelFormat dst_format = frameTypeToPixFormat(RM_DEFAULT_SOFTWARE_FRAME_TYPE);
    cpu_dst->format = dst_format;
    cpu_dst->width = cpu_src->width;
    cpu_dst->height = cpu_src->height;
    cpu_dst->pts = cpu_src->pts;
    cpu_dst->duration = cpu_src->duration;
    cpu_dst->colorspace = cpu_src->colorspace;
    cpu_dst->color_range = cpu_src->color_range;

    if (av_frame_get_buffer(cpu_dst, 32) < 0) {
        RM_LOGERROR("[RMPLAYER] Failed to transfer hw frame, allocate buffer error\n");
        av_frame_free(&cpu_src);
        av_frame_free(&cpu_dst);
        return false;
    }

    bool success = false;
    AVPixelFormat src_format = static_cast<AVPixelFormat>(cpu_src->format);

    // Convert the source frame to the target format
    if (src_format == dst_format) {
        success = (av_frame_copy(cpu_dst, cpu_src) >= 0);
    } else {
        SwsContext* sws = sws_getContext(
            cpu_src->width, cpu_src->height, src_format,
            cpu_dst->width, cpu_dst->height, dst_format,
            SWS_BILINEAR, nullptr, nullptr, nullptr);

        if (sws) {
            sws_scale(sws,
                static_cast<const uint8_t* const*>(cpu_src->data), cpu_src->linesize,
                0, cpu_src->height, cpu_dst->data, cpu_dst->linesize);
            sws_freeContext(sws);
            success = true;
        }
    }

    av_frame_free(&cpu_src);

    // Handle result
    if (success) {
        RM_LOGINFO("[RMPLAYER] Transfer hw frame successfully\n");
        out_cpu_frame = RmVideoFrame(cpu_dst, [](AVFrame*& frame) {
            if (frame) {
                av_frame_free(&frame);
            }
        });
        return true;
    } else {
        RM_LOGERROR("[RMPLAYER] Failed to transfer hw frame, convert format error\n");
        av_frame_free(&cpu_dst);
        return false;
    }
}

inline std::string debugStreamInfo(const RmStreamInfo& stream_info) {
    std::string info;

    // StreamInfo
    info += format_str("StreamInfo:"
        "\n  -> Info: duration = %lld us, start_time = %lld us, bit_rate = %lld, nb_streams = %d, aidx = %d, vidx = %d, io_seekable = %d",
        (long long)stream_info.duration,
        (long long)stream_info.start_time,
        (long long)stream_info.bit_rate,
        stream_info.stream_count,
        stream_info.audio_stream_idx,
        stream_info.video_stream_idx,
        stream_info.io_seekable);

    // VideoInfo
    info += "\nVideoInfo: ";
    if (stream_info.hasVideo()) {
        const auto& v = stream_info.video;
        const char* codec_name = avcodec_get_name(v.codec_id);
        const char* pix_fmt_name = av_get_pix_fmt_name(v.format);

        int64_t v_start_us = 0;
        int64_t v_duration_us = 0;
        if (isTimebaseValid(v.time_base)) {
            v_start_us = (v.start_time == AV_NOPTS_VALUE) ? AV_NOPTS_VALUE : av_rescale_q(v.start_time, v.time_base, RM_TIME_BASE_Q_US);
            v_duration_us = (v.duration <= 0) ? 0 : av_rescale_q(v.duration, v.time_base, RM_TIME_BASE_Q_US);
        }

        info += format_str("\n  -> StreamIdx: %d, Codec: %s (id=%d), Resolution: %dx%d, PixFmt: %s(%d)"
            "\n  -> Framerate: %d/%d, AvgFramerate: %d/%d, TimeBase: %d/%d, BitRate: %lld"
            "\n  -> StartTime: %lld us, Duration: %lld us, ColorSpace: %d, ColorRange: %d",
            v.stream_idx, codec_name ? codec_name : "unknown", v.codec_id, v.width, v.height,
            pix_fmt_name ? pix_fmt_name : "none", v.format,
            v.framerate.num, v.framerate.den,
            v.avg_frame_rate.num, v.avg_frame_rate.den,
            v.time_base.num, v.time_base.den,
            (long long)v.bit_rate,
            (long long)v_start_us, (long long)v_duration_us,
            v.color_space, v.color_range);
    } else {
        info += "None";
    }

    // AudioInfo
    info += "\nAudioInfo: ";
    if (stream_info.hasAudio()) {
        const auto& a = stream_info.audio;
        const char* codec_name = avcodec_get_name(a.codec_id);
        const char* sample_fmt_name = av_get_sample_fmt_name(a.format);

        int64_t a_start_us = 0;
        int64_t a_duration_us = 0;
        if (isTimebaseValid(a.time_base)) {
            a_start_us = (a.start_time == AV_NOPTS_VALUE) ? AV_NOPTS_VALUE : av_rescale_q(a.start_time, a.time_base, RM_TIME_BASE_Q_US);
            a_duration_us = (a.duration <= 0) ? 0 : av_rescale_q(a.duration, a.time_base, RM_TIME_BASE_Q_US);
        }

        info += format_str("\n  -> StreamIdx: %d, Codec: %s (id=%d), SampleRate: %d Hz, Channels: %d, SampleFmt: %s(%d)"
            "\n  -> TimeBase: %d/%d, BitRate: %lld, BlockAlign: %d, FrameSize: %d"
            "\n  -> StartTime: %lld us, Duration: %lld us",
            a.stream_idx, codec_name ? codec_name : "unknown", a.codec_id, a.sample_rate, a.channels,
            sample_fmt_name ? sample_fmt_name : "none", a.format,
            a.time_base.num, a.time_base.den,
            (long long)a.bit_rate, a.block_align, a.frame_size,
            (long long)a_start_us, (long long)a_duration_us);
    } else {
        info += "None";
    }

    // RuntimeConfig
    info += format_str("\nRuntimeConfig:"
        "\n  -> Info: seek_catchup_min_time = %lld us",
        (long long)stream_info.runtime_cfg.seek_catchup_min_time);

    return info;
}

inline std::string debugOpenOptionsInfo(const RmOpenOptions& opts) {
    std::string info;
    info += "OptionsInfo:";

    info += format_str("\n  -> url: %s", opts.url.c_str());

    info += format_str("\n  -> auto_play: %d, auto_reconnect = %d, seek_pos = %lld us, format: %s, frame_type: %s(%d), decoder_type: %s(%d)",
        opts.auto_play, 
        opts.auto_reconnect, 
        opts.seek_pos,
        opts.format.empty() ? "auto" : opts.format.c_str(),
        frameTypeString(opts.frame_type), static_cast<int>(opts.frame_type),
        decoderTypeString(opts.decoder_type), static_cast<int>(opts.decoder_type));

#ifdef RM_OS_WIN
    info += format_str("\n  -> D3D11 Device LUID: { LowPart: %lu, HighPart: %ld }",
        opts.platform_opts.target_d3d11_device_luid.LowPart,
        opts.platform_opts.target_d3d11_device_luid.HighPart);
#endif

#ifdef RM_OS_ANDROID
    info += format_str("\n  -> android_jvm: %p, android_surface: %p",
        getGlobalJavaVM(), opts.platform_opts.android_surface);
#endif

    // FFmpeg Input Options
    info += "\n  -> ff_open_input_opts:";
    if (opts.ff_open_input_opts.empty()) {
        info += " (empty)";
    } else {
        for (const auto& pair : opts.ff_open_input_opts) {
            info += format_str("\n    * %s = %s", pair.first.c_str(), pair.second.c_str());
        }
    }

    // FFmpeg Audio Options
    info += "\n  -> ff_open_audio_opts:";
    if (opts.ff_open_audio_opts.empty()) {
        info += " (empty)";
    } else {
        for (const auto& pair : opts.ff_open_audio_opts) {
            info += format_str("\n    * %s = %s", pair.first.c_str(), pair.second.c_str());
        }
    }

    // FFmpeg Video Options
    info += "\n  -> ff_open_video_opts:";
    if (opts.ff_open_video_opts.empty()) {
        info += " (empty)";
    } else {
        for (const auto& pair : opts.ff_open_video_opts) {
            info += format_str("\n    * %s = %s", pair.first.c_str(), pair.second.c_str());
        }
    }

    return info;
}

inline std::string ffEnumProtocols() {
    void* opaque = nullptr;
    const char* name = nullptr;
    std::string protocols;

    while ((name = avio_enum_protocols(&opaque, 0)) != nullptr) {
        if (!protocols.empty()) {
            protocols += ", ";
        }
        protocols += name;
    }

    return std::string("FFmpeg input protocols:") + protocols;
}

inline std::string ffVersion() {
    unsigned ver = avutil_version();
    unsigned major = (ver >> 16) & 0xff;
    unsigned minor = (ver >> 8) & 0xff;
    unsigned micro = ver & 0xff;

    return format_str("FFmpeg version: %d.%d.%d", major, minor, micro);
}

inline std::string ffCodecConfiguration() {
    const char* cfg = avcodec_configuration();
    if (cfg == nullptr) {
        return "N/A";
    }
    return std::string("FFmpeg codec configuration: ") + cfg;
}

inline std::string ffCodecList() {
    std::string info;

    void* opaque = nullptr;
    const AVCodec* c = nullptr;
    while ((c = av_codec_iterate(&opaque))) {
        info += format_str("[VDecoder] av_codec: is_decoder = %d, name = %s, long_name = %s\n",
                   av_codec_is_decoder(c), c->name, c->long_name);
    }

    return  info;
}

NAMESPACE_RIME_END


#ifdef RM_OS_WIN
#include "rm_utils_win.h"
#endif

#ifdef RM_OS_ANDROID
#include "rm_utils_android.h"
#endif