/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements audio/video demuxing and passes the 
  packets to the decoder.
 *******************************************************************/

#pragma once
#include <deque>
#include <vector>
#include <mutex>
#include "base/rm_types.h"
#include "base/rm_queue.h"
#include "rm_buffering_checker.h"

NAMESPACE_RIME_BEGIN

struct RmMediaQueueInfo {
    bool has_audio_stream{ false };
    bool has_video_stream{ false };
    int audio_pkt_count{ 0 };
    int video_pkt_count{ 0 };
    int audio_bytes{ 0 };
    int video_bytes{ 0 };
    int64_t audio_duration{ 0 };
    int64_t video_duration{ 0 };

    void reset() {
        has_audio_stream = false;
        has_video_stream = false;
        audio_pkt_count = 0;
        video_pkt_count = 0;
        audio_bytes = 0;
        video_bytes = 0;
        audio_duration = 0;
        video_duration = 0;
    }

    bool empty() {
        return audio_pkt_count == 0 && video_pkt_count == 0;
    }


    int64_t getMediaDuration() {
        int64_t duration = 0;

        if (has_audio_stream && has_video_stream) {
            duration = (std::min)(video_duration, audio_duration);
        } else if (has_audio_stream) {
            duration = audio_duration;
        } else if (has_video_stream) {
            duration = video_duration;
        }

        return duration;
    }
};

using RmContinueOpeningCallback = RmFunctor<bool(const RmOpenParams&, bool, AVFormatContext*, const RmStreamInfo&)>;
using RmDemuxerSeekDoneCallback = RmFunctor<void(int64_t, bool)>;
using RmPlaybackTimeCallback = RmFunctor<int64_t()>;
using RmCheckPipelineEmptyCallback = RmFunctor<bool(const RmStreamInfo&)>;

// RmDemuxer
class RmDemuxer : public RmPipeline {
    static constexpr int64_t kNoSeekPos = -1;

public:
    ~RmDemuxer() {
        if (m_running) {
            RM_LOGERROR("[Demuxer] Not closed before destruction\n");
            close();
        }
        RM_LOGINFO("[Demuxer] ~RmDemuxer destroyed\n");
    }

    void init(
        RmPlaybackEventHandler* event_handler,
        RmPacketQueue* audio_q, 
        RmPacketQueue* video_q, 
        std::mutex* mutex, 
        std::condition_variable* read_cond,
        std::shared_ptr<RmAVPacketPool> packet_pool) {

        m_event_handler = event_handler;
        m_audio_pkt_queue = audio_q;
        m_video_pkt_queue = video_q;
        m_read_mutex = mutex;
        m_read_cond = read_cond;
        m_packet_pool = packet_pool;

        m_buffering_checker.init(event_handler);
    }

    void setContinueOpeningCallback(RmContinueOpeningCallback cb) {
        m_continue_opening_cb = std::move(cb);
    }

    void setCheckPlaybackFinishCallback(RmBoolCallback cb) {
        m_check_playback_finished_cb = std::move(cb);
    }

    void setCheckPipelineEmptyCallback(RmCheckPipelineEmptyCallback cb) {
        m_check_pipeline_empty = std::move(cb);
    }

    void setSeekDoneCallback(RmDemuxerSeekDoneCallback cb) {
        m_seek_done_cb = std::move(cb);
    }

    void setPlaybackTimeCallback(RmPlaybackTimeCallback cb) {
        m_get_playback_time_cb = std::move(cb);
    }

public:
    void open(const RmOpenParams& open_params) {
        if (!isOpenOptionValid(open_params.opts)
            || m_audio_pkt_queue == nullptr 
            || m_video_pkt_queue == nullptr
            || m_read_mutex == nullptr
            || m_read_cond == nullptr
            || m_event_handler == nullptr
            || !m_continue_opening_cb 
            || !m_check_playback_finished_cb 
            || !m_check_pipeline_empty 
            || !m_seek_done_cb) {
            RM_LOGERROR("[Demuxer] Failed to open,params are invalid\n");
            m_continue_opening_cb(open_params, false, nullptr, RmStreamInfo());
            return;
        }
        if (m_thread.joinable()) {
            RM_LOGERROR("[Demuxer] Failed to open: work thread <%s> is running\n",
                thread_id_str(m_thread.get_id()).c_str());
            m_continue_opening_cb(open_params, false, nullptr, RmStreamInfo());
            return;
        }

        reset();

        m_session_id = open_params.session_id;
        m_active = true;
        m_running = true;
        m_paused = false;

        // Start thread to read stream and demux packets
        m_thread = std::thread(&RmDemuxer::_readThread, this, open_params);
        RM_LOGINFO("[Demuxer] Demuxer opened, thread = %s, url = %s\n", 
            thread_id_str(m_thread.get_id()).c_str(), open_params.opts.url.c_str());
    }

    void close() {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[Demuxer] Close demuxer\n");
        m_running = false;
        wakeup();

        if (m_thread.joinable()) {
            m_thread.join();
        }
        m_thread = std::thread();

        if (m_fmt_ctx) {
            avformat_close_input(&m_fmt_ctx);
        }
        reset();
    };

    void pause(bool paused) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[Demuxer] Pause demuxer, old = %d, new = %d\n", m_paused.load(), paused);
        m_paused = paused;
        wakeup();
    };

    void suspend(bool suspended) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[Demuxer] Suspend demuxer, old = %d, new = %d\n", m_suspended.load(), suspended);
        m_suspended = suspended;
        wakeup();
    }

    bool seek(int64_t target_pos) {
        if (!isActive()) {
            return false;
        }
        if (m_seek_pending) {
            RM_LOGERROR("[Demuxer] Seek pending now, ignore seeking to %.2f s\n", us2sec(target_pos));
            return false;
        }

        int64_t expected = kNoSeekPos;
        if (!m_seek_target_pos.compare_exchange_strong(expected, target_pos, 
            std::memory_order_release, std::memory_order_relaxed)) {
            RM_LOGERROR("[Demuxer] Seeking now, ignore seeking to %.2f s\n", us2sec(target_pos));
            return false;
        }
        RM_LOGINFO("[Demuxer] Starting to seek to %.2f s\n", us2sec(target_pos));

        m_interrupt_read_frame = true;
        m_seek_req_time = now_time_us();
        wakeup();
        return true;
    }

    bool isClosed() {
        return !m_running;
    }

    bool isSeeking() {
        return m_seek_target_pos.load() != kNoSeekPos;
    }

    bool isBuffering() {
        return m_buffering_checker.isBuffering();
    }

    bool isSeekPending() {
        return m_seek_pending.load();
    }

    void completePendingSeek(bool success) {
        if (!isActive()) {
            return;
        }

        if (m_seek_pending) {
            int64_t now = now_time_us();
            int64_t total_cost = now - m_seek_req_time;
            int64_t pending_cost = now - m_seek_pending_time;
            RM_LOGINFO("[Demuxer] All seek completed, pos = %.2f s, success = %d, total-cost = %lld ms, pending-cost = %lld ms\n",
                us2sec(m_seek_pending_pos.load()), success, us2ms(total_cost), us2ms(pending_cost));

            m_seek_pending = false;
            m_seek_pending_pos = 0;
            m_seek_pending_time = 0;
            m_seek_req_time = 0;
        }
    }

public:
    bool isEofReached() {
        return m_eof_reached.load();
    }

    int64_t getBufferedDuration() {
        return m_buffered_duration;
    }

    bool isLocalQueueEmpty() {
        return m_local_pkt_queue_empty;
    }

private:
    static int _ff_interrupt_callback(void* opaque) {
        auto* demuxer = static_cast<RmDemuxer*>(opaque);
        if (!demuxer) {
            return AVERROR_EXIT;
        }
        if (!demuxer->m_running) {
            return AVERROR_EXIT;
        }
        if (demuxer->m_opened && demuxer->m_interrupt_read_frame) {
            return AVERROR_EXIT;
        }

        return 0;
    }

    void _readThread(const RmOpenParams& open_params) {
        // Open stream
        RmStreamInfo stream_info;
        AVFormatContext* fmt_ctx = _openStream(open_params.opts, 5, stream_info);

        if (!fmt_ctx || !m_running || !stream_info.hasMedia()) {
            if (fmt_ctx) { avformat_close_input(&fmt_ctx); }
            m_continue_opening_cb(open_params, false, nullptr, RmStreamInfo());
            return;
        } 
        
        // Continue opening
        bool prepared = m_continue_opening_cb(open_params, true, fmt_ctx, stream_info);
        if (!prepared) {
            RM_LOGERROR("[Demuxer] Failed to continue opening\n");
            if (fmt_ctx) { avformat_close_input(&fmt_ctx);}
            return;
        }

        // Success
        m_opened = true;
        m_fmt_ctx = fmt_ctx;
        _demuxLoop(stream_info);
    }

    void _demuxLoop(RmStreamInfo stream_info) {
        RM_LOGINFO("[Demuxer] Enter loop\n");
        size_t max_buffer_byte_size = calcMaxBufferByteSize(stream_info, 5);
        int64_t playable_duration = RM_PLAYABLE_DURATION * 1000;
        int64_t max_local_duration = playable_duration + 2000 * 1000;
        int64_t network_error_count = 0;
        bool keep_buffering = true;
        RmMediaQueueInfo local_pkt_queue_info;

        while (m_running) {
            if (m_suspended.load()) {
                wait_for(RM_SUSPEND_SLEEP_TIME);
                continue; // Suspended
            }

            // Seek
            if (m_seek_target_pos.load() != kNoSeekPos) {
                m_interrupt_read_frame = false;

                bool success = _handleSeekRequest(stream_info);
                if (success) {
                    keep_buffering = true;
                }
                continue;
            }

            _updateLocalQueueInfo(stream_info, local_pkt_queue_info);

            // If queues are full, no need to read more
            int64_t local_duration = local_pkt_queue_info.getMediaDuration();
            size_t total_bytes = m_video_pkt_queue->byte_size() + m_audio_pkt_queue->byte_size();
            total_bytes += local_pkt_queue_info.audio_bytes + local_pkt_queue_info.video_bytes;

            if ((local_duration >= max_local_duration) || total_bytes > max_buffer_byte_size) {
                wait_for(10);
                continue;
            }

            // Check buffering
            m_buffering_checker.check(playable_duration, local_duration, m_paused, 
                m_eof_reached, m_check_pipeline_empty(stream_info));

            // Check playback finished
            if (m_eof_reached && !m_playback_finished) {
                m_playback_finished = m_check_playback_finished_cb();
            }
            if (m_playback_finished) {
                wait_for(10);
                continue;
            }

            // Read packet from stream
            AVPacket* pkt = m_packet_pool->acquire();
            if (!pkt) {
                wait_for(10);
                continue;
            }

            int64_t read_start_time = now_time_us();
            bool got_packet = false;
            
            if (m_seek_target_pos.load(std::memory_order_acquire) == kNoSeekPos) {
                m_interrupt_read_frame.store(false, std::memory_order_release);
            }

            int read_ret = av_read_frame(m_fmt_ctx, pkt);
            int64_t read_cost = now_time_us() - read_start_time;

            if (read_ret >= 0) {  // Normal
                m_eof_reached = false;
                m_playback_finished = false;
                got_packet = true;

                // Push the packet into cache
                if (pkt->stream_index == stream_info.audio_stream_idx
                    || pkt->stream_index == stream_info.video_stream_idx) {

                    if (pkt->stream_index == stream_info.audio_stream_idx) {
                        pkt->time_base = stream_info.audio.time_base;
                    } else {
                        pkt->time_base = stream_info.video.time_base;
                    }

                    m_local_pkt_queue.push_back(pkt);
                    _updateLocalQueueInfo(stream_info, local_pkt_queue_info);
                    local_duration = local_pkt_queue_info.getMediaDuration();
                } else {
                    m_packet_pool->release(pkt);
                }
            } else if (read_ret == AVERROR_EOF) { // EOF
                m_packet_pool->release(pkt);

                if (!m_eof_reached) {
                    RM_LOGINFO("[Demuxer] Stream reached the end\n");
                    m_eof_reached = true;

                    if (stream_info.hasAudio()) {
                        AVPacket* eof_pkt = allocPlaceholderPacket(m_packet_pool.get(),
                            stream_info.audio_stream_idx, RM_BUFFERTYPE_EOF);
                        m_local_pkt_queue.push_back(eof_pkt);
                    }
                    if (stream_info.hasVideo()) {
                        AVPacket* eof_pkt = allocPlaceholderPacket(m_packet_pool.get(),
                            stream_info.video_stream_idx, RM_BUFFERTYPE_EOF);
                        m_local_pkt_queue.push_back(eof_pkt);
                    }
                }
            } else if (isReadFrameFatalError(read_ret)) { // Fatal error, close pipeline
                m_packet_pool->release(pkt);

                RM_LOGERROR("[Demuxer] av_read_frame fatal error, read_ret = %d(%s)\n",
                    read_ret, avError(read_ret).c_str());
                m_close_pipeline_cb(m_session_id, RmCloseError{ RM_CLOSE_REASON_READ_STREAM_ERROR, read_ret });
                break; // Quit loop
            } else if (isReadFrameNetworkError(read_ret)) { // Network error
                m_packet_pool->release(pkt);

                network_error_count++;
                if (network_error_count > RM_MAX_NETWORK_ERROR_TIMES) {
                    RM_LOGERROR("[Demuxer] av_read_frame network error have exceeded the limit, read_ret = %d(%s)\n",
                        read_ret, avError(read_ret).c_str());
                    m_close_pipeline_cb(m_session_id, RmCloseError{ RM_CLOSE_REASON_NETWORK_ERROR, read_ret });
                    break; // Quit loop
                }
            } else if(read_ret == AVERROR_EXIT) {
                m_packet_pool->release(pkt);
                RM_LOGINFO("[Demuxer] av_read_frame EXIT error, ret = %d (%s)\n", read_ret, avError(read_ret).c_str());

                // If it wasn't interrupted by us, it might be due to an incorrect internal 
                // state cache, so we reset the error state.
                if (m_running.load() && !m_interrupt_read_frame.load()) {
                    if (m_fmt_ctx && m_fmt_ctx->pb && m_fmt_ctx->pb->error == AVERROR_EXIT) {
                        m_fmt_ctx->pb->error = 0;
                    }
                    wait_for(10);
                }

            } else { // Error
                m_packet_pool->release(pkt);
                RM_LOGINFO("[Demuxer] av_read_frame error, ret = %d (%s)\n", read_ret, avError(read_ret).c_str());
            } // av_read_frame

            if (!isReadFrameNetworkError(read_ret)) {
                network_error_count = 0;
            }

            // Reset keep buffering
            if (m_eof_reached || m_playback_finished || local_duration > playable_duration) {
                keep_buffering = false;
            }
            
            // Conditionally pop packets
            bool slow_to_read = read_cost > 100 * 1000; // 100ms

            while(!keep_buffering)
            {
                AVPacket* local_pkt = nullptr;
                
                if (slow_to_read || m_eof_reached || m_playback_finished) {
                    // If reading is slow or eof reached, pop all packets. 
                    if (!m_local_pkt_queue.empty()) {
                        local_pkt = m_local_pkt_queue.front();
                        m_local_pkt_queue.pop_front();
                         _updateLocalQueueInfo(stream_info, local_pkt_queue_info);
                    } else {
                        if (slow_to_read) {
                            keep_buffering = true;
                        }
                    }
                } else {
                    // Pop packets until local duration is less than playable duration
                    int64_t local_duration = local_pkt_queue_info.getMediaDuration();

                    if (local_duration > playable_duration) {
                        local_pkt = m_local_pkt_queue.front();
                        m_local_pkt_queue.pop_front();
                         _updateLocalQueueInfo(stream_info, local_pkt_queue_info);
                    }
                }
                
                // Push the local packet into queue
                if (local_pkt) {
                    if (local_pkt->stream_index == stream_info.audio_stream_idx) {
                        m_audio_pkt_queue->push(local_pkt);
                    } else if (local_pkt->stream_index == stream_info.video_stream_idx) {
                        m_video_pkt_queue->push(local_pkt);
                    } else {
                        RM_LOGERROR("[Demuxer] Invalid stream index in packet\n");
                        m_packet_pool->release(local_pkt);
                    }

                    continue;
                } else {
                    break;
                }
            } // while
            
            // Idle
            if (m_paused && m_seek_target_pos != kNoSeekPos && !m_seek_pending) {
                wait_for(RM_PAUSE_SLEEP_TIME);
            } else {
                // If a packet is not successfully retrieved, pause for a period  
                // of time to avoid CPU over-spinning (idle spinning).
                if (!got_packet) {
                    wait_for(10);
                }
            }
        }

        // Quit loop
        RM_LOGINFO("[Demuxer] Quit loop\n");
    }

    AVFormatContext* _openStream(const RmOpenOptions& opts, int max_retries, RmStreamInfo& stream_info) {
        std::string url = opts.url;
        RM_LOGINFO("[Demuxer] Start to open stream, url = %s, max_retries = %d\n", url.c_str(), max_retries);

        if (url.empty()) {
            RM_LOGERROR("[Demuxer] Failed to open, Url is empty\n");
            return nullptr;
        }

        // Setup opts
        AVDictionary* av_open_opts = nullptr;
        for (auto it = opts.ff_open_input_opts.begin(); it != opts.ff_open_input_opts.end(); it++) {
            av_dict_set(&av_open_opts, it->first.c_str(), it->second.c_str(), 0);
        }

        if (url.find("rtmp://", 0) == 0 || url.find("rtsp://", 0) == 0) {
            // For RTMP/RTSP streams, the `opts` parameter must not include a `timeout` field. 
            // Otherwise, `avformat_open_input` will remain blocked indefinitely.
            av_dict_set(&av_open_opts, "timeout", nullptr, 0);
        }

        // Specify stream format
        const AVInputFormat* input_format = nullptr;
        if (!opts.format.empty()) {
            input_format = getAVInputFormat(opts.format.c_str());
        }

        // Start to open stream
        int64_t start_time = now_time_ms();
        int retry_count = 0;
        AVFormatContext* fmt_ctx = nullptr;
        bool success = false;

        while (retry_count < max_retries && m_running) {
            retry_count++;

            // Alloc format context
            if (!fmt_ctx) {
                fmt_ctx = avformat_alloc_context();
                if (!fmt_ctx) {
                    RM_LOGERROR("[Demuxer] Failed to allocate format context.\n");
                    break;
                }
                fmt_ctx->interrupt_callback.callback = _ff_interrupt_callback;
                fmt_ctx->interrupt_callback.opaque = this;
            }

            AVDictionary* opts = nullptr;
            if (av_dict_copy(&opts, av_open_opts, 0) != 0) {
                break; // Failed
            }

            // Open input
            int open_ret = avformat_open_input(&fmt_ctx, url.c_str(), input_format, &opts);
            av_dict_free(&opts);
            if (!m_running) {
                break; // Failed
            }

            // Find stream info
            int find_ret = 0;
            if (open_ret == 0) { 
                find_ret = avformat_find_stream_info(fmt_ctx, nullptr);
                if (!m_running) {
                    break; // Failed
                }
                if (find_ret == 0) {
                    success = true;
                    break; // Success
                }
            }

            // Failed
            if (!success) {
                if (open_ret == AVERROR_HTTP_NOT_FOUND ||
                    open_ret == AVERROR_HTTP_UNAUTHORIZED ||
                    open_ret == AVERROR_HTTP_FORBIDDEN ||
                    open_ret == AVERROR(ENOENT) ||
                    open_ret == AVERROR(EPERM)) {
                    RM_LOGERROR("[Demuxer] Fatal open error (ret = %d, err = %s), stop retrying.\n",
                        open_ret, avError(open_ret).c_str());
                    break; // Failed
                }

                if (fmt_ctx) {
                    avformat_close_input(&fmt_ctx);
                }
                if (!m_running) {
                    break; // Failed
                }

                // Delay and retry
                int delay = 300 + 1000 * retry_count;
                RM_LOGWARN("[Demuxer] Open failed [Retry %d/%d, Delay: %dms] open_ret = %d (%s), find_ret = %d (%s)\n",
                    retry_count, max_retries, delay, open_ret, avError(open_ret).c_str(), find_ret, avError(find_ret).c_str());

                wait_for(delay);
                continue;
            }
        }

        // Open failed
        av_dict_free(&av_open_opts);
        if (!success || !fmt_ctx) {
            RM_LOGERROR("[Demuxer] Failed to open stream after max retries, running = %d\n", m_running.load());
            if (fmt_ctx) {
                avformat_close_input(&fmt_ctx);
            }
            return nullptr;
        }

        // Open successfully
        // Find stream index
        int video_stream_idx = -1;
        int audio_stream_idx = -1;
        RmAudioStream audio_stream;
        RmVideoStream video_stream;

        for (unsigned int i = 0; i < fmt_ctx->nb_streams; i++) {
            AVStream* stream = fmt_ctx->streams[i];
            if (stream == nullptr || stream->codecpar == nullptr) {
                continue;
            }

            if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && video_stream_idx < 0) {
                video_stream_idx = i;
                video_stream.from_avstream(stream);
            } else if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && audio_stream_idx < 0) {
                audio_stream_idx = i;
                audio_stream.from_avstream(stream);
            }
        }

        // Check stream index
        if (audio_stream_idx < 0 && video_stream_idx < 0) {
            RM_LOGERROR("[Demuxer] Failed to open, Cannot find stream %s index: aidx = %d, vidx = %d\n",
                url.c_str(), audio_stream_idx, video_stream_idx);
            avformat_close_input(&fmt_ctx);
            return nullptr;
        }

        // Success
        RM_LOGINFO("[Demuxer] Stream opened, url = %s, cost = %lld ms\n",
            url.c_str(), now_time_ms() - start_time);

        stream_info.start_time = fmt_ctx->start_time;
        stream_info.duration = fmt_ctx->duration;
        stream_info.bit_rate = fmt_ctx->bit_rate;
        stream_info.stream_count = fmt_ctx->nb_streams;
        stream_info.video_stream_idx = video_stream_idx;
        stream_info.audio_stream_idx = audio_stream_idx;
        stream_info.io_seekable = (fmt_ctx->pb != nullptr && fmt_ctx->pb->seekable != 0);

        stream_info.video = video_stream;
        stream_info.audio = audio_stream;

        // Init runtime configures
        int64_t ref_frame_duration = 0;
        if (stream_info.hasVideo()) {
            ref_frame_duration = calcSingleFrameDuration(stream_info, RM_MEDIATYPE_VIDEO);
        } else {
            ref_frame_duration = calcSingleFrameDuration(stream_info, RM_MEDIATYPE_AUDIO);
        }
        
        stream_info.runtime_cfg.seek_catchup_min_time = static_cast<int64_t>(ref_frame_duration * 2);
        
        RM_LOGINFO("[Demuxer] Stream info: duration = %.2f s, nb_streams = %d, seek_catchup_min_time = %lld"
            ", aidx = %d, atimebs = %d/%d, vidx = %d, vtimebs = %d/%d, vsize = %dx%d\n",
            double(stream_info.duration) / AV_TIME_BASE, stream_info.stream_count, stream_info.runtime_cfg.seek_catchup_min_time,
            stream_info.audio_stream_idx, stream_info.audio.time_base.num, stream_info.audio.time_base.den,
            stream_info.video_stream_idx, stream_info.video.time_base.num, stream_info.video.time_base.den,
            stream_info.video.width, stream_info.video.height);

        return fmt_ctx;
    }

    bool _handleSeekRequest(const RmStreamInfo& stream_info) {
        int64_t seek_target_pos = m_seek_target_pos;

        if (!isStreamSeekable(stream_info)) {
            RM_LOGERROR("[Demuxer] Cannot seek while stream is not seekable, pos = %lld\n", us2sec(seek_target_pos));
            m_seek_target_pos = kNoSeekPos;
            m_seek_pending = false;
            m_seek_done_cb(seek_target_pos, false);
            return false; // Failed
        }

        int64_t fixed_seek_pos = seek_target_pos;
        int64_t seek_stream_pos = 0;
        int seek_stream_idx = -1;

        // Select a stream for seeking
        if (stream_info.hasVideo()) { // Video
            // Clamp seek target pos
            if (stream_info.video.start_time != AV_NOPTS_VALUE) {
                int64_t start_time = av_rescale_q(stream_info.video.start_time, stream_info.video.time_base, AV_TIME_BASE_Q);
                if (fixed_seek_pos < start_time) {
                    fixed_seek_pos = start_time;
                }
            }
            if (stream_info.video.duration > 0 && stream_info.video.duration != AV_NOPTS_VALUE) {
                
                int64_t seek_max = av_rescale_q(stream_info.video.duration, stream_info.video.time_base, AV_TIME_BASE_Q);
                seek_max = seek_max - stream_info.runtime_cfg.seek_catchup_min_time;
                if (fixed_seek_pos > seek_max) {
                    fixed_seek_pos = seek_max;
                }
            }

            seek_stream_idx = stream_info.video_stream_idx;
            seek_stream_pos = av_rescale_q(fixed_seek_pos, AV_TIME_BASE_Q, stream_info.video.time_base);
        } else { // Audio
            // Clamp seek target pos
            if (stream_info.audio.start_time != AV_NOPTS_VALUE) {
                int64_t start_time = av_rescale_q(stream_info.audio.start_time, stream_info.audio.time_base, AV_TIME_BASE_Q);
                if (fixed_seek_pos < start_time) {
                    fixed_seek_pos = start_time;
                }
            }
            if (stream_info.audio.duration > 0 && stream_info.audio.duration != AV_NOPTS_VALUE) {
                int64_t seek_max = av_rescale_q(stream_info.audio.duration, stream_info.audio.time_base, AV_TIME_BASE_Q);
                seek_max = seek_max - stream_info.runtime_cfg.seek_catchup_min_time;
                if (fixed_seek_pos > seek_max) {
                    fixed_seek_pos = seek_max;
                }
            }

            seek_stream_idx = stream_info.audio_stream_idx;
            seek_stream_pos = av_rescale_q(fixed_seek_pos, AV_TIME_BASE_Q, stream_info.audio.time_base);
        }

        // Seek the nearest key frame preceding the target stream pos
        int ret = avformat_seek_file(m_fmt_ctx, seek_stream_idx, INT64_MIN, seek_stream_pos, 
            seek_stream_pos, AVSEEK_FLAG_BACKWARD);
        bool success = ret >= 0;

        if (success) {
            RM_LOGINFO("[Demuxer] Seek done and waiting for catch-up frame results, seek_pos = %.2f (%.2f s)\n",
                us2sec(seek_target_pos), us2sec(fixed_seek_pos));

            m_eof_reached = false;
            m_playback_finished = false;
            m_seek_pending = true; // Pending seek operation for catching up
            m_seek_pending_pos = fixed_seek_pos;
            m_seek_pending_time = now_time_us();
            m_buffering_checker.cancel(); // Cancel buffering
            m_seek_target_pos = kNoSeekPos;
            _clearLocalQueue();

            if (m_fmt_ctx && m_fmt_ctx->pb) {
                m_fmt_ctx->pb->error = 0;
                m_fmt_ctx->pb->eof_reached = 0;
            }

            m_seek_done_cb(fixed_seek_pos, true); // Success
        } else {
            RM_LOGERROR("[Demuxer] avformat_seek_file error, seek_pos = %.2f (%.2f s), ret = %d (%s)\n", 
                us2sec(seek_target_pos), us2sec(fixed_seek_pos), ret, avError(ret).c_str());
            m_seek_target_pos = kNoSeekPos;
            m_seek_pending = false;
            m_seek_done_cb(seek_target_pos, false); // Failed
        }

        return success;
    }

    size_t calcMaxBufferByteSize(const RmStreamInfo& stream_info, int seconds) {
        int64_t total_bit_rate = 0;

        if (stream_info.bit_rate > 0) {
            total_bit_rate = stream_info.bit_rate;
        } else {
            if (stream_info.hasVideo() && stream_info.video.bit_rate > 0) {
                total_bit_rate += stream_info.video.bit_rate;
            }
            if (stream_info.hasAudio() && stream_info.audio.bit_rate > 0) {
                total_bit_rate += stream_info.audio.bit_rate;
            }
        }

        if (total_bit_rate <= 0) {
            return 20 * 1024 * 1024;
        }

        int64_t target_size = (total_bit_rate / 8) * seconds;
        const int64_t min_size = 20 * 1024 * 1024LL;  // 20MB
        const int64_t max_size = 80 * 1024 * 1024LL; // 80MB

        return static_cast<size_t>((std::max)(min_size, (std::min)(max_size, target_size)));
    }

    void reset() {
        resetBaseParams();
        _clearLocalQueue();

        m_eof_reached = false;
        m_playback_finished = false;
        m_buffering_checker.reset();

        m_interrupt_read_frame = false;
        m_seek_target_pos = kNoSeekPos;
        m_seek_req_time = 0;
        m_seek_pending = false;
        m_seek_pending_time = 0;
    }

    void wait_for(int ms) {
        std::unique_lock<std::mutex> lock(*m_read_mutex);
        m_read_cond->wait_for(lock, std::chrono::milliseconds(ms));
    }

    void wakeup() {
        m_read_cond->notify_all();
    }

    void _clearLocalQueue() {
        if (m_packet_pool) {
            for (auto* pkt : m_local_pkt_queue) {
                m_packet_pool->release(pkt);
            }
        }
        m_local_pkt_queue.clear();
        m_buffered_duration = 0;
        m_local_pkt_queue_empty = true;
    }

    void _updateLocalQueueInfo(const RmStreamInfo& stream_info, RmMediaQueueInfo& local_pkt_queue_info) {
        local_pkt_queue_info.reset();

        if (stream_info.hasVideo() || stream_info.hasAudio()) {
            local_pkt_queue_info.has_audio_stream = stream_info.hasAudio();
            local_pkt_queue_info.has_video_stream = stream_info.hasVideo();

            for (const auto& pkt : m_local_pkt_queue) {
                if (stream_info.audio_stream_idx >= 0
                    && pkt->stream_index == stream_info.audio_stream_idx) {
                    local_pkt_queue_info.audio_duration += av_rescale_q(pkt->duration, pkt->time_base, RM_TIME_BASE_Q_US);
                    local_pkt_queue_info.audio_pkt_count++;
                    local_pkt_queue_info.audio_bytes += (pkt->size + sizeof(AVPacket));
                }
                if (stream_info.video_stream_idx >= 0
                    && pkt->stream_index == stream_info.video_stream_idx) {
                    local_pkt_queue_info.video_duration += av_rescale_q(pkt->duration, pkt->time_base, RM_TIME_BASE_Q_US);
                    local_pkt_queue_info.video_pkt_count++;
                    local_pkt_queue_info.video_bytes += (pkt->size + sizeof(AVPacket));
                }
            }
        }

        // Update info
        m_local_pkt_queue_empty = local_pkt_queue_info.empty();

        if (local_pkt_queue_info.has_audio_stream && local_pkt_queue_info.has_video_stream) {
            m_buffered_duration = (std::min)(local_pkt_queue_info.audio_duration, local_pkt_queue_info.video_duration);
        } else if (local_pkt_queue_info.has_audio_stream) {
            m_buffered_duration = local_pkt_queue_info.audio_duration;
        } else if (local_pkt_queue_info.has_video_stream) {
            m_buffered_duration = local_pkt_queue_info.video_duration;
        } else {
            m_buffered_duration = 0;
        }
    }

private:
    std::thread m_thread;

    std::deque<AVPacket*> m_local_pkt_queue;
    std::atomic<bool> m_local_pkt_queue_empty{ true };
    std::atomic<int64_t> m_buffered_duration{ 0 };

    std::mutex* m_read_mutex{ nullptr };
    std::condition_variable* m_read_cond{ nullptr };
    RmPacketQueue* m_audio_pkt_queue{ nullptr };
    RmPacketQueue* m_video_pkt_queue{ nullptr };
    std::shared_ptr<RmAVPacketPool> m_packet_pool;
   
    AVFormatContext* m_fmt_ctx{ nullptr };
    std::atomic<bool> m_eof_reached{ false };
    std::atomic<bool> m_playback_finished{ false };

    RmContinueOpeningCallback m_continue_opening_cb;
    RmPlaybackTimeCallback m_get_playback_time_cb;
    RmBoolCallback m_check_playback_finished_cb;
    RmCheckPipelineEmptyCallback m_check_pipeline_empty;
    RmBufferingChecker m_buffering_checker;

    std::atomic<bool> m_interrupt_read_frame{ false };

    // Seek
    std::atomic<int64_t> m_seek_target_pos{ 0 };
    std::atomic<int64_t> m_seek_req_time{ 0 };
    std::atomic<bool> m_seek_pending{ false };
    std::atomic<int64_t> m_seek_pending_pos{ 0 };
    std::atomic<int64_t> m_seek_pending_time{ 0 };
    RmDemuxerSeekDoneCallback m_seek_done_cb;
};

NAMESPACE_RIME_END
