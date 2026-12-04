/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements video decoding and passes the decoded 
  frames to the renderer.
 *******************************************************************/

#pragma once
#include <mutex>
#include <atomic>
#include <deque>
#include <vector>
#include "base/rm_types.h"
#include "base/rm_queue.h"
#include "base/rm_utils_av.h"

NAMESPACE_RIME_BEGIN

namespace details {

struct RmVideoDecoderContext {
    AVCodecContext* codec_ctx = nullptr;
    
    // Software decoding
    SwsContext* sws_ctx = nullptr;

    // Hardware decoding
    AVPixelFormat hw_pix_fmt = AV_PIX_FMT_NONE;
    AVBufferRef* hw_device_ctx = nullptr;
#ifdef RM_OS_ANDROID
    AVMediaCodecContext* mediacodec_ctx = nullptr;
#endif

    AVBufferRef* hw_frames_ctx = nullptr;
    int hw_frames_ctx_width = 0;
    int hw_frames_ctx_height = 0;
    AVPixelFormat hw_frames_ctx_sw_fmt = AV_PIX_FMT_NONE;
};

// createHwDeviceContext
inline bool createHwDeviceContext(const RmOpenOptions& opts, AVCodecContext* codec_ctx, const AVCodec* codec,
    AVBufferRef*& dst_hw_device_ctx, AVPixelFormat& dst_hw_pix_fmt) {
    AVHWDeviceType hw_device_type = AV_HWDEVICE_TYPE_NONE;
    AVBufferRef* hw_device_ctx = nullptr;
    int create_ret = 0;

    // Create hwdevice_ctx
#if defined(RM_OS_WIN)
    hw_device_type = AV_HWDEVICE_TYPE_D3D11VA;

    // Create a device using an specified LUID.
    if (isValidLUID(opts.platform_opts.target_d3d11_device_luid)) {
        RM_LOGINFO("[VDecoder] Create d3d11 device using luid\n");
        // Create device on the same GPU which LUID represents.
        ID3D11Device* target_d3d11_device = createD3D11Device(opts.platform_opts.target_d3d11_device_luid);

        // Initialize and bind FFmpeg hardware context
        if (target_d3d11_device) {
            hw_device_ctx = av_hwdevice_ctx_alloc(hw_device_type);
            if (hw_device_ctx) {
                AVHWDeviceContext* device_ctx = reinterpret_cast<AVHWDeviceContext*>(hw_device_ctx->data);
                AVD3D11VADeviceContext* d3d11va_ctx = reinterpret_cast<AVD3D11VADeviceContext*>(device_ctx->hwctx);
                d3d11va_ctx->device = target_d3d11_device; // Release by FFmpeg automatically 

                int ret = av_hwdevice_ctx_init(hw_device_ctx);
                if (ret != 0) {
                    RM_LOGERROR("[VDecoder] av_hwdevice_ctx_init error, ret = %d\n", ret);
                    av_buffer_unref(&hw_device_ctx);
                }
            } else {
                target_d3d11_device->Release();
            }
}
    }

    // If creation fails, create d3d11 device internally by FFmpeg
    // In systems with multiple GPUs, the device created internally by FFmpeg 
    // may not be the same as the one used for final rendering. In such cases, 
    // the external renderer will be unable to use the GPU frames decoded by 
    // FFmpeg for rendering.
    if (!hw_device_ctx) {
        RM_LOGINFO("[VDecoder] Create d3d11 device internally by FFmpeg\n");
        create_ret = av_hwdevice_ctx_create(&hw_device_ctx, hw_device_type, nullptr, nullptr, 0);
    }
#elif defined(RM_OS_DARWIN)
    hw_device_type = AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
    create_ret = av_hwdevice_ctx_create(&hw_device_ctx, hw_device_type, nullptr, nullptr, 0);
#elif defined(RM_OS_ANDROID)
    hw_device_type = AV_HWDEVICE_TYPE_MEDIACODEC;
    create_ret = av_hwdevice_ctx_create(&hw_device_ctx, hw_device_type, nullptr, nullptr, 0);
#elif defined(RM_OS_LINUX)
    hw_device_type = AV_HWDEVICE_TYPE_VAAPI;
    create_ret = av_hwdevice_ctx_create(&hw_device_ctx, hw_device_type, nullptr, nullptr, 0);
#endif

    const char* hw_device_name = av_hwdevice_get_type_name(hw_device_type);
    if (hw_device_name == nullptr) {
        hw_device_name = "unknown_hwdev";
    }
    if (hw_device_ctx == nullptr) {
        RM_LOGERROR("[VDecoder] Failed to create hw_device_ctx for %s, ret = %d (%s)\n",
            hw_device_name, create_ret, avError(create_ret).c_str());
        return false;
    }

    // Find the target hardware pixel formats supported by this decoder
    AVPixelFormat hw_pix_fmt = AV_PIX_FMT_NONE;

    for (int i = 0;; i++) {
        const AVCodecHWConfig* hw_config = avcodec_get_hw_config(codec, i);
        if (!hw_config) {
            break;
        }

        if ((hw_config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
            hw_config->device_type == hw_device_type) {
            hw_pix_fmt = hw_config->pix_fmt;
            break;
        }
    }

    if (hw_pix_fmt == AV_PIX_FMT_NONE) {
        RM_LOGERROR("[VDecoder] Codec does not support hardware device type %s\n", hw_device_name);
        av_buffer_unref(&hw_device_ctx);
        return false;
    }

    // Success
    RM_LOGINFO("[VDecoder] Hardware acceleration created: %s\n", hw_device_name);
    dst_hw_device_ctx = hw_device_ctx;
    dst_hw_pix_fmt = hw_pix_fmt;

    return true;
}

#ifdef RM_OS_ANDROID
inline void releaseMediaCodecContext(AVCodecContext* codec_ctx, AVMediaCodecContext*& mediacodec_ctx) {
    if (!mediacodec_ctx) {
        return;
    }

    bool mediacodec_ctx_released = false;
    if (codec_ctx && codec_ctx->hwaccel_context) {
        mediacodec_ctx_released = (codec_ctx->hwaccel_context == mediacodec_ctx);
        av_mediacodec_default_free(codec_ctx);
    }

    if (!mediacodec_ctx_released && mediacodec_ctx) {
        av_freep(&mediacodec_ctx);
    }

    mediacodec_ctx = nullptr;
}

inline AVMediaCodecContext* createAndInitMediaCodecContext(const RmOpenOptions& opts, AVCodecContext* codec_ctx) {
    if (codec_ctx == nullptr) {
        RM_LOGERROR("[VDecoder] Cannot create AVMediaCodecContext, codec_ctx is null\n");
                return nullptr;
    }
    if (opts.platform_opts.android_surface == nullptr) {
        RM_LOGERROR("[VDecoder] Cannot create AVMediaCodecContext, android_surface is null\n");
        return nullptr;
    }

    AVMediaCodecContext* mediacodec_ctx = av_mediacodec_alloc_context();
    if (!mediacodec_ctx) {
        RM_LOGERROR("[VDecoder] Failed to alloc AVMediaCodecContext\n");
        return nullptr;
    }

    int ret = av_mediacodec_default_init(codec_ctx, mediacodec_ctx, opts.platform_opts.android_surface);
    if (ret != 0) {
        RM_LOGERROR("[VDecoder] av_mediacodec_default_init failed, ret = %d(%s)\n", ret,
                    avError(ret).c_str());
        releaseMediaCodecContext(codec_ctx, mediacodec_ctx);
        mediacodec_ctx = nullptr;
    }

    return mediacodec_ctx;
}

#endif // RM_OS_ANDROID

inline void destroyDecoderContext(RmVideoDecoderContext& decoder_ctx) {
#ifdef RM_OS_ANDROID
    releaseMediaCodecContext(decoder_ctx.codec_ctx, decoder_ctx.mediacodec_ctx);
    decoder_ctx.mediacodec_ctx = nullptr;
#endif

    if (decoder_ctx.codec_ctx) {
        avcodec_free_context(&decoder_ctx.codec_ctx);
        decoder_ctx.codec_ctx = nullptr;
    }

    if (decoder_ctx.sws_ctx) {
        sws_freeContext(decoder_ctx.sws_ctx);
        decoder_ctx.sws_ctx = nullptr;
    }

    if (decoder_ctx.hw_device_ctx) {
        av_buffer_unref(&decoder_ctx.hw_device_ctx);
        decoder_ctx.hw_device_ctx = nullptr;
    }

    if (decoder_ctx.hw_frames_ctx) {
        av_buffer_unref(&decoder_ctx.hw_frames_ctx);
        decoder_ctx.hw_frames_ctx = nullptr;
    }
    decoder_ctx.hw_frames_ctx_sw_fmt = AV_PIX_FMT_NONE;
    decoder_ctx.hw_frames_ctx_width = 0;
    decoder_ctx.hw_frames_ctx_height = 0;

    decoder_ctx.hw_pix_fmt = AV_PIX_FMT_NONE;
}

inline bool checkDecoderContextValid(const RmVideoDecoderContext& decoder_ctx, RmDecodeType decoder_type) {
    if (decoder_ctx.codec_ctx == nullptr) {
        return false;
    }

    if (decoder_type == RM_DECODE_TYPE_SOFTWARE
        && decoder_ctx.sws_ctx == nullptr) {
        return false;
    }

    if (decoder_type == RM_DECODE_TYPE_HARDWARE) {
        if (decoder_ctx.hw_device_ctx == nullptr || decoder_ctx.hw_pix_fmt == AV_PIX_FMT_NONE) {
            return false;
        }
#ifdef RM_OS_ANDROID
        if (decoder_ctx.mediacodec_ctx == nullptr) {
            return false;
        }
#endif
    }
   
    return true;
}

} // namespace details

// RmVideoDecoder
class RmVideoDecoder : public RmPipeline {
public:
    ~RmVideoDecoder() {
        if (m_running) {
            RM_LOGERROR("[VDecoder] Not closed before destruction\n");
            close();
        }
        RM_LOGINFO("[VDecoder] ~RmVideoDecoder destroyed\n");
    }

    void init(RmPacketQueue* pkt_queue, RmFrameQueue* frame_queue) {
        m_video_pkt_queue = pkt_queue;
        m_video_frame_queue = frame_queue;
    }

    void setSeekDoneCallback(RmDecoderSeekDoneCallback cb) {
        m_seek_done_cb = std::move(cb);
    }

public:
    bool open(const RmOpenParams& open_params, const RmStreamInfo& stream_info, AVCodecParameters* codec_params) {
        if (codec_params == nullptr
            || m_video_pkt_queue == nullptr
            || m_video_frame_queue == nullptr
            || !m_seek_done_cb) {
            RM_LOGERROR("[VDecoder] Failed to open, Params are invalid\n");
            return false;
        }
        if (m_thread.joinable()) {
            RM_LOGERROR("[VDecoder] Failed to open: work thread <%s> is running\n", 
                thread_id_str(m_thread.get_id()).c_str());
            return false;
        }

        int64_t open_start_time = now_time_ms();
        reset();

        // Create decoder context
        bool success = _createDecoderContext(open_params.opts, codec_params, m_decoder_ctx);

        if (!success || !checkDecoderContextValid(m_decoder_ctx, open_params.opts.decoder_type)) {
            RM_LOGERROR("[VDecoder] Failed to open, create decoder context error\n");
            destroyDecoderContext(m_decoder_ctx);
            return false;
        }

        AVCodecParameters* copied_params = avcodec_parameters_alloc();
        int copy_ret = avcodec_parameters_copy(copied_params, codec_params);
        if (copy_ret < 0) {
            RM_LOGERROR("[VDecoder] Failed to open, avcodec_parameters_copy error: %d\n", copy_ret);
            destroyDecoderContext(m_decoder_ctx);
            avcodec_parameters_free(&copied_params);
            return false;
        }

        // Success
        // m_decoder_ctx has already been inited
        m_codec_params = copied_params;
        m_session_id = open_params.session_id;
        m_options = open_params.opts;
        m_active = true;
        m_running = true;
        m_paused = false;
        m_opened = true;

        // Start decoder thread
        m_thread = std::thread(&RmVideoDecoder::videoDecodeLoop, this, stream_info);
        RM_LOGINFO("[VDecoder] Decoder opened, thread = %s, cost = %lld ms\n", 
            thread_id_str(m_thread.get_id()).c_str(), now_time_ms() - open_start_time);

        return true;
    }

    void close() {
        if (!isActive()) {
            return;
        }

        int64_t start_time = now_time_ms();
        m_running = false;
        wakeup();

        if (m_thread.joinable()) {
            m_thread.join();
        }
        m_thread = std::thread();
        
        reset();
        RM_LOGINFO("[VDecoder] VDecoder closed, cost = %lld ms\n", now_time_ms() - start_time);
    };

    void pause(bool paused) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[VDecoder] Pause decoder, old = %d, new = %d\n", m_paused.load(), paused);
        m_paused = paused;
        wakeup();
    };

    void suspend(bool suspended) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[VDecoder] Suspend decoder, old = %d, new = %d\n", m_suspended.load(), suspended);
        m_suspended = suspended;
        wakeup();
    }

    bool isSeeking() {
        return m_seeking.load();
    }

    void wakeup() {
        if (!isActive()) {
            return;
        }

        m_video_pkt_queue->wakeup_pop_wait();
        m_video_frame_queue->wakeup_push_wait();
    }

    // public:
#ifdef RM_OS_ANDROID
void rebuild(jobject surface) {
    if (!isActive() || !isOpened() || !m_codec_params || !surface  || getGlobalJavaVM() == nullptr) {
        return;
    }

    jobject new_surface = acquireGlobalObjectRef(surface);
    jobject old_sufrace = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_rebuild_mutex);
        old_sufrace = m_rebuild_surface;
        m_rebuild_surface = new_surface;
    }
    releaseGlobalObjectRef(old_sufrace);

    m_should_rebuild.store(true);
    wakeup();
}
#else
void rebuild() {
    if (!isActive() || !isOpened() || !m_codec_params) {
        return;
    }

    m_should_rebuild.store(true);
    wakeup();
}
#endif

private:
    void videoDecodeLoop(RmStreamInfo stream_info) {
        RM_LOGINFO("[VDecoder] Enter loop\n");
        AVFrame* received_frame = av_frame_alloc();
        AVFrame* hw_transfered_frame = av_frame_alloc();

        RmGopQueue prev_gop_pkt_queue(200, stream_info.video.time_base);

        while (m_running) {
            if (m_suspended.load()) {
                wait_for(RM_SUSPEND_SLEEP_TIME);
                continue; // Suspended
            }

            // Rebuild the decoder
            if (m_should_rebuild.exchange(false)) {
                bool success = _rebuildDecoder(stream_info, prev_gop_pkt_queue);
                if (!success) {
                    RM_LOGERROR("[VDecoder] Rebuild decoder failed, close pipeline\n");
                    if (m_close_pipeline_cb) {
                        m_close_pipeline_cb(m_session_id, RmCloseError{ RM_CLOSE_REASON_REBUILD_VIDEO_DECODE_ERROR, -1 });
                    }

                    // If the rebuild fails, we must exit the loop immediately; otherwise, the application will 
                    // crash due to attempts to access resources associated with a decoder that has already 
                    // been released.
                    break;
                }

                continue;
            }

            // Peek packet
            AVPacket* peek_pkt = nullptr;
            bool has_ptk = m_video_pkt_queue->peek(&peek_pkt);
            bool is_restricted = true;

            if (has_ptk && peek_pkt != nullptr) {
                RmBufferType pkt_type = getPacketType(peek_pkt);
                if (pkt_type == RM_BUFFERTYPE_SEEK 
                    || pkt_type == RM_BUFFERTYPE_EOF) {
                    is_restricted = false;
                }
            }

            if (is_restricted) {
                // If queue is full, no read to read more
                size_t seeking_capacity = (std::max)(size_t(20), m_video_frame_queue->max_size());
                size_t max_allowed_size = m_seeking.load() ? seeking_capacity : m_video_frame_queue->max_size();
                if (m_video_frame_queue->size() >= max_allowed_size) {
                    wait_for(10);
                    continue;
                }

                // Pause
                bool can_paused = true;
                if (m_seeking) {
                    can_paused = false;
                }

                if (m_paused && can_paused) {
                    wait_for(RM_PAUSE_SLEEP_TIME);
                    continue;
                }
            }

            // Read packet from queue
            AVPacket* pkt = m_video_pkt_queue->pop(RM_VIDEO_DECODING_POP_TIMEOUT);
            if (!pkt) {
                continue;
            }

            if (!isPlaceholderPacket(pkt)) {
                prev_gop_pkt_queue.push(pkt);
            }

            RmBufferType pkt_type = getPacketType(pkt);
            
            // Handle seek packet
            if (pkt_type == RM_BUFFERTYPE_SEEK) {
                RM_LOGINFO("[VDecoder] Receive seek packet, pos = %.2f s\n", us2sec(pkt->pts));
                m_video_frame_queue->clear();
                prev_gop_pkt_queue.clear();
                avcodec_flush_buffers(m_decoder_ctx.codec_ctx);

                m_seek_target_pos = pkt->pts;
                m_seeking = true;
                m_video_pkt_queue->release(pkt);

                // Push seek frame to queue
                AVFrame* frame = allocPlaceholderFrame(m_video_frame_queue->pool(), RM_BUFFERTYPE_SEEK);
                frame->pts = m_seek_target_pos;
                m_video_frame_queue->push(frame);
                continue;
            } 

            // Handle EOF packet
            if (pkt_type == RM_BUFFERTYPE_EOF) {
                RM_LOGINFO("[VDecoder] Receive EOF packet\n");

                // Drains remaining frames in the decoder
                int drain_send_ret = avcodec_send_packet(m_decoder_ctx.codec_ctx, nullptr);
                int drain_frame_count = 0;

                if (drain_send_ret == 0 || drain_send_ret == AVERROR_EOF) {
                    while (m_running) {
                        int recv_ret = receiveFrame(received_frame, hw_transfered_frame, stream_info.video.time_base);

                        if (recv_ret != 0) {
                            if (recv_ret != AVERROR_EOF && recv_ret != AVERROR(EAGAIN)) {
                                RM_LOGERROR("[VDecoder] Drains avcodec_receive_frame error, ret = %d (%s)\n",
                                    recv_ret, avError(recv_ret).c_str());
                            }
                            break;
                        } else {
                            drain_frame_count++;
                        }
                    } // while

                    RM_LOGINFO("[VDecoder] Drains %d remaining frames in the decoder at EOF\n", drain_frame_count);
                }

                // Restore seeking state if needed
                if (m_seeking.load()) {
                    int64_t seek_pos = m_seek_target_pos;
                    RM_LOGERROR("[VDecoder] Restore seeking state at EOF. seek_pos = %.2f s\n", us2sec(seek_pos));

                    m_seeking = false;
                    m_seek_target_pos = 0;
                    m_seek_done_cb(RM_MEDIATYPE_VIDEO, seek_pos, false);
                }

                // Release the packet
                m_video_pkt_queue->release(pkt);
                continue;
            }

            // Handle normal packet
            AVRational time_base = pkt->time_base;
            if (!isTimebaseValid(time_base)) {
                time_base = stream_info.video.time_base;
            }

            // Send packets to the decoder and receive decoded frames in a loop.
            int send_ret = avcodec_send_packet(m_decoder_ctx.codec_ctx, pkt);

            // Drain frames to retry to send the packet when EAGAIN
            if (send_ret == AVERROR(EAGAIN)) {
                RM_LOGERROR("[VDecoder] avcodec_send_packet returned EAGAIN, draining frames to retry...\n");
                int retry_drain_count = 0;
                int max_retry_count = RM_SEND_PACKET_EAGAIN_MAX_RETRY_COUNT;
                bool success = false;

                while (retry_drain_count < max_retry_count && m_running) {
                    retry_drain_count++;

                    // Receive frame
                    int recv_ret = receiveFrame(received_frame, hw_transfered_frame, time_base);

                    if (recv_ret != 0) {
                        if (isReceiveFrameFatalError(recv_ret)) {
                            RM_LOGERROR("[VDecoder] Fatal error while draining frames, ret = %d (%s)\n",
                                recv_ret, avError(recv_ret).c_str());
                            break;
                        } else {
                            RM_LOGWARN("[VDecoder] Non-fatal error while draining frames, ret = %d (%s)\n",
                                recv_ret, avError(recv_ret).c_str());
                            wait_for(2);
                        }
                    }

                    // Send packet
                    int again_send_ret = avcodec_send_packet(m_decoder_ctx.codec_ctx, pkt);
                    if (again_send_ret == 0) {
                        success = true;
                        break;
                    }
                    if (isSendPacketFatalError(again_send_ret)) {
                        RM_LOGINFO("[VDecoder] avcodec_send_packet fatal error while handling EAGAIN, ret = %d (%s)\n", 
                            again_send_ret, avError(again_send_ret).c_str());
                        break;
                    }
                } // while

                if (!success) {
                    RM_LOGERROR("[VDecoder] Failed to send packet after draining, drop the packet\n");
                    m_video_pkt_queue->release(pkt);
                    continue;
                } else {
                    send_ret = 0;
                }
            } // EAGAIN

            // Handle the avcodec_send_packet result
            if (send_ret == 0) { // Ok, receive all frames
                while (m_running) {
                    int recv_ret = receiveFrame(received_frame, hw_transfered_frame, time_base);

                    if (recv_ret != 0) {
                        if (recv_ret != AVERROR(EAGAIN) && recv_ret != AVERROR_EOF) {
                            RM_LOGERROR("[VDecoder] avcodec_receive_frame error, ret = %d (%s)\n", recv_ret, avError(recv_ret).c_str());
                        }
                        break;
                    }
                }
            } else if (isSendPacketFatalError(send_ret)) { // Fatal error, async close the pipeline
                RM_LOGINFO("[VDecoder] avcodec_send_packet fatal error, ret = %d (%s)\n", send_ret, avError(send_ret).c_str());
                m_close_pipeline_cb(m_session_id, RmCloseError{ RM_CLOSE_REASON_VIDEO_DECODE_ERROR, send_ret });
                break; // Quit loop
            } else if (send_ret == AVERROR_EOF) {
                RM_LOGINFO("[VDecoder] avcodec_send_packet: AVERROR_EOF\n");
                wait_for(10);
            } else {
                RM_LOGINFO("[VDecoder] avcodec_send_packet error, ret = %d (%s)\n", send_ret, avError(send_ret).c_str());
                wait_for(10);
            } // avcodec_send_packet

            // Free packet
            m_video_pkt_queue->release(pkt);
        }

        // Quit loop
        av_frame_free(&hw_transfered_frame);
        av_frame_free(&received_frame);
        RM_LOGINFO("[VDecoder] Quit loop\n");
    }

    void reset() {
        resetBaseParams();
        m_options = RmOpenOptions();
        m_seeking = false;
        m_seek_target_pos = 0;

        m_should_rebuild = false;
#ifdef RM_OS_ANDROID
        jobject surface = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_rebuild_mutex);
            surface = m_rebuild_surface;
            m_rebuild_surface = nullptr;
        }
        releaseGlobalObjectRef(surface);
#endif

        if (m_codec_params) {
            avcodec_parameters_free(&m_codec_params);
            m_codec_params = nullptr;
        }

        destroyDecoderContext(m_decoder_ctx);
    }

    // Use the condition variable in the queue to wait for events, 
    // enabling the entire loop to respond to events.
    void wait_for(int ms) {
        m_video_frame_queue->wait_for_push(ms);
    }

    int receiveFrame(AVFrame* received_frame, AVFrame* hw_transfered_frame, 
        AVRational time_base) {

        int recv_ret = avcodec_receive_frame(m_decoder_ctx.codec_ctx, received_frame);
        if (recv_ret != 0) {
            return recv_ret;
        }
        // recv_ret == 0

        // Calculate pts
        received_frame->time_base = time_base;
        int64_t pts = getFramePts(received_frame);
        if (pts == AV_NOPTS_VALUE) {
            RM_LOGERROR("[VDecoder] Cannot get frame pts\n");
            pts = 0; // In this case, use the preceding and succeeding frames to predict the PTS.
        }

        // Handle the seek catch-up
        bool is_catchup_frame = false;
        if (m_seeking.load()) {
            // If the frame's PTS has not yet reached the seek target, drop it; otherwise, stop catching up.
            if (pts < m_seek_target_pos
                && (m_seek_target_pos - pts > 0)) {
                av_frame_unref(received_frame);
                return 0; // Success, drop the frame
            } else {
                RM_LOGINFO("[VDecoder] Seek catch-up completed. target = %.2f s, frame_pts = %.2f s\n",
                    us2sec(m_seek_target_pos), us2sec(pts));
                m_seeking = false;
                is_catchup_frame = true;
                m_seek_done_cb(RM_MEDIATYPE_VIDEO, m_seek_target_pos, true);
            }
        }

        void* frame_opaque = (is_catchup_frame ? bufferTypeToOpaque(RM_BUFFERTYPE_CATCHUP) : nullptr);

        // GPU Rendering
        if (m_options.frame_type == RM_FRAME_TYPE_GPU_Texture) {
            AVFrame* hw_frame = m_video_frame_queue->acquire();
            av_frame_move_ref(hw_frame, received_frame);
            if (hw_frame) {
                // Push texture frame into queue
                hw_frame->opaque = frame_opaque;
                hw_frame->pts = pts;
                m_video_frame_queue->push(hw_frame);
            }
            av_frame_unref(received_frame);
            return 0; // Success
        }

        // CPU Rendering
        AVFrame* src_frame = received_frame;

        // If it is a hardware pixel format, download it from GPU to CPU
        if (received_frame->format == m_decoder_ctx.hw_pix_fmt || received_frame->hw_frames_ctx) {
            int transfer_ret = av_hwframe_transfer_data(hw_transfered_frame, received_frame, 0);
            if (transfer_ret != 0) {
                RM_LOGERROR("[VDecoder] Failed to transfer HW frame data to RAM, ret = %d (%s)\n",
                    transfer_ret, avError(transfer_ret).c_str());
                av_frame_unref(received_frame);
                return RM_ERROR_HW_TRANSFER_DATA; // Failed
            }

            // Copy properties
            av_frame_copy_props(hw_transfered_frame, received_frame);
            src_frame = hw_transfered_frame;
        }

        // Allocate target frame
        AVFrame* dst_frame = m_video_frame_queue->acquire();
        if (!dst_frame) {
            av_frame_unref(hw_transfered_frame);
            av_frame_unref(received_frame);
            return RM_ERROR_ALLOC_AVFRAME; // Failed
        }
        
        av_frame_copy_props(dst_frame, src_frame);
        
        // Allocate buffer of target frame
        AVPixelFormat dst_format = frameTypeToPixFormat(m_options.frame_type);
        dst_frame->format = dst_format;
        dst_frame->width = m_decoder_ctx.codec_ctx->width;
        dst_frame->height = m_decoder_ctx.codec_ctx->height;
        dst_frame->pts = received_frame->pts;
        
        if (av_frame_get_buffer(dst_frame, 32) < 0) {
            RM_LOGERROR("[VDecoder] Failed to allocate buffer for dst_frame\n");
            m_video_frame_queue->release(dst_frame);
            av_frame_unref(hw_transfered_frame);
            av_frame_unref(received_frame);
            return RM_ERROR_GET_BUFFER; // Failed
        }

        // Dynamically updating SwsContext
        m_decoder_ctx.sws_ctx = sws_getCachedContext(m_decoder_ctx.sws_ctx,
            src_frame->width, src_frame->height, (AVPixelFormat)src_frame->format,
            dst_frame->width, dst_frame->height, dst_format,
            SWS_BILINEAR, nullptr, nullptr, nullptr
        );
        if (!m_decoder_ctx.sws_ctx) {
            RM_LOGERROR("[VDecoder] Failed to initialize SwsContext\n");
            m_video_frame_queue->release(dst_frame);
            av_frame_unref(hw_transfered_frame);
            av_frame_unref(received_frame);
            return RM_ERROR_UPDATE_SWSCONTEXT; // Failed
        }

        // Convert the source frame to the target format
        sws_scale(m_decoder_ctx.sws_ctx,
            static_cast<const uint8_t* const*>(src_frame->data), src_frame->linesize,
            0, src_frame->height, dst_frame->data, dst_frame->linesize);

        // Update time info
        AVRational src_tb = isTimebaseValid(src_frame->time_base) ? src_frame->time_base : time_base;
        int64_t duration_us = 0;
        if (src_frame->duration > 0 && isTimebaseValid(src_tb)) {
            duration_us = av_rescale_q(src_frame->duration, src_tb, RM_TIME_BASE_Q_US);
        }
        
        dst_frame->time_base = RM_TIME_BASE_Q_US;
        dst_frame->pts = pts;
        dst_frame->duration = duration_us;
        dst_frame->opaque = frame_opaque;
        
        // Push converted frame into queue
        m_video_frame_queue->push(dst_frame);

        // Clear frames
        av_frame_unref(hw_transfered_frame);
        av_frame_unref(received_frame);

        return 0;
    }

    bool _createDecoderContext(const RmOpenOptions& opts, AVCodecParameters* codec_params,
        details::RmVideoDecoderContext& decoder_ctx) {
        if (codec_params == nullptr) {
            destroyDecoderContext(decoder_ctx);
            return false;
        }

        // Find the decoder and allocate a CodecContext
        const AVCodec* codec = nullptr;

#ifdef RM_OS_ANDROID
        if (opts.decoder_type == RM_DECODE_TYPE_HARDWARE) {
            codec = findAndroidHwDecoderById(codec_params->codec_id);
        }
#endif
        if (!codec) {
            codec = avcodec_find_decoder(codec_params->codec_id);
        }
        if (!codec) {
            RM_LOGERROR("[VDecoder] avcodec_find_decoder error: %d\n", static_cast<int>(codec_params->codec_id));
            destroyDecoderContext(decoder_ctx);
            return false;
        }
        RM_LOGINFO("[VDecoder] Decoder found for id <%d>: name = %s (%s) \n",
            static_cast<int>(codec->id), codec->name, codec->long_name);

        // Create codec context
        decoder_ctx.codec_ctx = avcodec_alloc_context3(codec);
        if (!decoder_ctx.codec_ctx) {
            RM_LOGERROR("[VDecoder] Failed to open, avcodec_alloc_context3 error\n");
            destroyDecoderContext(decoder_ctx);
            return false;
        }

        int ret = avcodec_parameters_to_context(decoder_ctx.codec_ctx, codec_params);
        if (ret < 0) {
            RM_LOGERROR("[VDecoder] Failed to open, avcodec_parameters_to_context error, ret = %d\n", ret);
            destroyDecoderContext(decoder_ctx);
            return false;
        }

        // Setup opts
        AVDictionary* open_opts = nullptr;
        for (const auto& it : opts.ff_open_video_opts) {
            av_dict_set(&open_opts, it.first.c_str(), it.second.c_str(), 0);
        }

        // Initialize decoder
        bool all_success = false;

        if (opts.decoder_type == RM_DECODE_TYPE_HARDWARE) {
            // Hardware decoding
            bool succ = details::createHwDeviceContext(opts, decoder_ctx.codec_ctx, codec, 
                decoder_ctx.hw_device_ctx, decoder_ctx.hw_pix_fmt);

            if (succ && decoder_ctx.hw_device_ctx != nullptr) {
                bool ready_to_open = true;
#ifdef RM_OS_ANDROID
                decoder_ctx.mediacodec_ctx = details::createAndInitMediaCodecContext(opts, decoder_ctx.codec_ctx);
                ready_to_open = (decoder_ctx.mediacodec_ctx != nullptr);
#endif
                if (ready_to_open) {
                    decoder_ctx.codec_ctx->opaque = this;
                    decoder_ctx.codec_ctx->get_format = RmVideoDecoder::_ff_get_hw_decode_pix_format;
                    decoder_ctx.codec_ctx->hw_device_ctx = av_buffer_ref(decoder_ctx.hw_device_ctx);

                    int ret = avcodec_open2(decoder_ctx.codec_ctx, codec, &open_opts);
                    if (ret == 0) {
                        all_success = true;
                        RM_LOGINFO("[VDecoder] Hardware decoder opened\n");
                    } else {
                        RM_LOGERROR("[VDecoder] Hardware avcodec_open2 error, ret = %d(%s)\n", ret, avError(ret).c_str());
                        decoder_ctx.codec_ctx->opaque = nullptr;
                        decoder_ctx.codec_ctx->get_format = nullptr;
                        av_buffer_unref(&decoder_ctx.codec_ctx->hw_device_ctx);
                    }
                } // ready_to_open
            }

        } else {
            // Software decoding
            int ret = avcodec_open2(decoder_ctx.codec_ctx, codec, &open_opts);
            if (ret == 0) {
                AVPixelFormat pixel_format = frameTypeToPixFormat(opts.frame_type);
                decoder_ctx.sws_ctx = sws_getContext(
                    decoder_ctx.codec_ctx->width, decoder_ctx.codec_ctx->height, decoder_ctx.codec_ctx->pix_fmt,
                    decoder_ctx.codec_ctx->width, decoder_ctx.codec_ctx->height, pixel_format,
                    SWS_BILINEAR, nullptr, nullptr, nullptr
                );

                if (decoder_ctx.sws_ctx == nullptr) {
                    RM_LOGERROR("[VDecoder] sws_getContext error\n");
                } else {
                    all_success = true;
                    RM_LOGINFO("[VDecoder] Software decoder opened\n");
                }
            } else {
                RM_LOGERROR("[VDecoder] Software avcodec_open2 error. ret = %d(%s)\n", ret, avError(ret).c_str());
            }
        }

        av_dict_free(&open_opts);

        // Failed, cleaning up resources.
        if (!all_success) {
            destroyDecoderContext(decoder_ctx);
            return false;
        }

        // Success
        return true;
    }

    // _ff_get_hw_decode_pix_format for ffmpeg
    static AVPixelFormat _ff_get_hw_decode_pix_format(AVCodecContext* ctx, const AVPixelFormat* pix_fmts) {
        RmVideoDecoder* decoder = (RmVideoDecoder*)(ctx->opaque);
        if (decoder == nullptr) {
            return AV_PIX_FMT_NONE;
        }

        details::RmVideoDecoderContext& decoder_ctx = decoder->m_decoder_ctx;
        AVPixelFormat target_hw_pix_fmt = decoder_ctx.hw_pix_fmt;
        
        // Find the target hardware pixel format
        const AVPixelFormat* p = pix_fmts;
        for (; *p != AV_PIX_FMT_NONE; ++p) {
            if (*p == target_hw_pix_fmt) {
                break;
            }
        }
        if (*p == AV_PIX_FMT_NONE) {
            RM_LOGERROR("[VDecoder] Cannot find target hardware format.\n");
            return AV_PIX_FMT_NONE;
        }

#ifdef RM_OS_WIN
        if (ctx->width <= 0 || ctx->height <= 0) {
            RM_LOGERROR("[VDecoder] Invalid frame size in get_format: %dx%d\n", ctx->width, ctx->height);
            return AV_PIX_FMT_NONE;
        }

        AVPixelFormat target_sw_fmt = AV_PIX_FMT_NV12;

        // Test whether it hits the cached hw-frames-ctx
        if (decoder_ctx.hw_frames_ctx
            && decoder_ctx.hw_frames_ctx_width == ctx->width
            && decoder_ctx.hw_frames_ctx_height == ctx->height
            && decoder_ctx.hw_frames_ctx_sw_fmt == target_sw_fmt
            && decoder_ctx.hw_pix_fmt == target_hw_pix_fmt) {

            RM_LOGINFO("[VDecoder] Hits cached hw-frames-ctx in getFmt\n");
            av_buffer_unref(&ctx->hw_frames_ctx);
            ctx->hw_frames_ctx = av_buffer_ref(decoder_ctx.hw_frames_ctx);
            return *p;
        }

        // Alloc hardware frames context
        AVBufferRef* hw_frames_ctx_ref = av_hwframe_ctx_alloc(ctx->hw_device_ctx);
        if (!hw_frames_ctx_ref) {
            RM_LOGERROR("[VDecoder] Failed to allocate hwframe context\n");
            return AV_PIX_FMT_NONE;
        }

        // Calc pool size
        int hw_frame_pool_size = static_cast<int>(calcVideoFrameQueueSize()) * 3;
        hw_frame_pool_size = (std::max)(hw_frame_pool_size, int(10));
        if (hw_frame_pool_size > 32) {
            RM_LOGERROR("[VDecoder] Video frame queue size is too large, reset hw_frame_pool_size to 32\n");
            hw_frame_pool_size = 32;
        }

        // Configure D3D11VA frame context parameters
        auto* hw_frames_ctx = reinterpret_cast<AVHWFramesContext*>(hw_frames_ctx_ref->data);
        auto* d3d11_frames_ctx = reinterpret_cast<AVD3D11VAFramesContext*>(hw_frames_ctx->hwctx);

        hw_frames_ctx->format = target_hw_pix_fmt;
        hw_frames_ctx->sw_format = target_sw_fmt;
        hw_frames_ctx->width = ctx->width;
        hw_frames_ctx->height = ctx->height;
        hw_frames_ctx->initial_pool_size = hw_frame_pool_size; // Frame pool size

        d3d11_frames_ctx->BindFlags = D3D11_BIND_DECODER | D3D11_BIND_SHADER_RESOURCE;
        d3d11_frames_ctx->MiscFlags = D3D11_RESOURCE_MISC_SHARED;

        // Initialize hardware frame context
        int ret = av_hwframe_ctx_init(hw_frames_ctx_ref);
        if (ret < 0) {
            RM_LOGERROR("[VDecoder] Failed to initialize hwframe context, ret = %d\n", ret);
            av_buffer_unref(&hw_frames_ctx_ref);
            return AV_PIX_FMT_NONE;
        }

        // Bind hardware frame context to decoder context
        av_buffer_unref(&ctx->hw_frames_ctx);
        ctx->hw_frames_ctx = hw_frames_ctx_ref;

        // Save hw-frames-ctx cache
        av_buffer_unref(&decoder_ctx.hw_frames_ctx);
        decoder_ctx.hw_frames_ctx = av_buffer_ref(hw_frames_ctx_ref);
        decoder_ctx.hw_frames_ctx_width = hw_frames_ctx->width;
        decoder_ctx.hw_frames_ctx_height = hw_frames_ctx->height;
        decoder_ctx.hw_frames_ctx_sw_fmt = hw_frames_ctx->sw_format;
#endif

        return *p;
    }

    bool _rebuildDecoder(const RmStreamInfo& stream_info, const RmGopQueue& prev_gop_pkt_queue) {
        if (m_codec_params == nullptr) {
            RM_LOGERROR("[VDecoder] Failed to rebuild decoder, m_codec_params is empty\n");
            return false;
        }

        int64_t start_time = now_time_ms();
        RM_LOGINFO("[VDecoder] Start to rebuild decoder, gop_qsize = %d\n", prev_gop_pkt_queue.size());
        RM_LOGINFO("[VDecoder] Prev GOP queue info: %s", prev_gop_pkt_queue.queue_info().c_str());
        
        // Prepare opts
        RmOpenOptions open_opts = m_options;

#ifdef RM_OS_ANDROID
        jobject surface = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_rebuild_mutex);
            surface = m_rebuild_surface;
            m_rebuild_surface = nullptr;
        }
        open_opts.platform_opts.setAndroidSurface(surface);
        releaseGlobalObjectRef(surface);
#endif
        if (!isOpenOptionValid(open_opts)) {
            RM_LOGERROR("[VDecoder] Failed to rebuild decoder, open_opts is invalid\n");
            return false;
        }

        // Destroy old decoder
        destroyDecoderContext(m_decoder_ctx);

        if (!m_running) {
            RM_LOGERROR("[VDecoder] Failed to rebuild decoder, decoder has been stopped\n");
            return false;
        }

        // Recreate decoder
        bool success = _createDecoderContext(open_opts, m_codec_params, m_decoder_ctx);

        if (!success || !checkDecoderContextValid(m_decoder_ctx, open_opts.decoder_type)) {
            RM_LOGERROR("[VDecoder] Failed to rebuild, create decoder context error\n");
            destroyDecoderContext(m_decoder_ctx);
            return false;
        }
        if (!m_running) {
            RM_LOGERROR("[VDecoder] Failed to rebuild decoder, decoder has been stopped\n");
            destroyDecoderContext(m_decoder_ctx);
            return false;
        }

        // Success
        m_options = std::move(open_opts);

        RM_LOGINFO("[VDecoder] Decoder rebuilt (cost = %llu ms), about to feed prev pkts\n",
            now_time_ms() - start_time);

        // Feed prev packets including key frame into new decoder
        auto& gop_pkts = prev_gop_pkt_queue.packets();
        AVFrame* received_frame = m_video_frame_queue->acquire();

        for (AVPacket* pkt : gop_pkts) {
            if (!m_running) {
                RM_LOGWARN("[VDecoder] Stop feeding pkts into new decoder, decoder has been stopped\n");
                break;
            }
            if (pkt == nullptr || isPlaceholderPacket(pkt)) {
                continue;
            }

            int send_ret = avcodec_send_packet(m_decoder_ctx.codec_ctx, pkt);
            if (send_ret == 0) {
                while (true) {
                    if (!m_running) {
                        RM_LOGWARN("[VDecoder] Stop feeding pkts (avcodec_receive_frame), decoder has been stopped\n");
                        break;
                    }

                    int recv_ret = avcodec_receive_frame(m_decoder_ctx.codec_ctx, received_frame);
                    if (recv_ret != 0) {
                        if (recv_ret != AVERROR(EAGAIN) && recv_ret != AVERROR_EOF) {
                            RM_LOGERROR("[VDecoder] Rebuild avcodec_receive_frame error, ret = %d (%s)\n", recv_ret, avError(recv_ret).c_str());
                        }
                        break;
                    } else {
                        av_frame_unref(received_frame);
                    }
                }
            } else if (isSendPacketFatalError(send_ret)) {
                break;
            }
        }

        m_video_frame_queue->release(received_frame);
        RM_LOGINFO("[VDecoder] Rebuild decoder completed, cost = %lld ms\n", now_time_ms() - start_time);

        return true;
    }

private:
    std::thread m_thread;
    RmPacketQueue* m_video_pkt_queue = nullptr;
    RmFrameQueue* m_video_frame_queue = nullptr;

    RmOpenOptions m_options;
    AVCodecParameters* m_codec_params = nullptr;
    details::RmVideoDecoderContext m_decoder_ctx;

    // Rebuild
    std::atomic<bool> m_should_rebuild{ false };
#ifdef RM_OS_ANDROID
    std::mutex m_rebuild_mutex;
    jobject m_rebuild_surface = nullptr;
#endif

    // Seeking
    std::atomic<bool> m_seeking{ false };
    std::atomic<int64_t> m_seek_target_pos{ 0 };
    RmDecoderSeekDoneCallback m_seek_done_cb;
};

NAMESPACE_RIME_END
