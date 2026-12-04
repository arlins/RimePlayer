/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements the management and control of the player.
 *******************************************************************/

#pragma once
#include <iostream>
#include <thread>
#include <cstdio>
#include <cmath>
#include <memory>
#include "base/rm_types.h"
#include "base/rm_queue.h"
#include "base/rm_utils_av.h"
#include "base/rm_object_pool.h"
#include "rm_demuxer.h"
#include "rm_clock.h"
#include "rm_audio_decoder.h"
#include "rm_audio_renderer.h"
#include "rm_video_decoder.h"
#include "rm_video_renderer.h"


NAMESPACE_RIME_BEGIN

// RmPlaybackEngine
class RmPlaybackEngine : public std::enable_shared_from_this<RmPlaybackEngine> {
public:
    static std::shared_ptr<RmPlaybackEngine> createShared() {
        std::shared_ptr<RmPlaybackEngine> engine(new RmPlaybackEngine);
        return engine;
    }

    ~RmPlaybackEngine() { 
        RM_ASSERT(m_stream_state == RM_STREAM_CLOSED);
        RM_ASSERT(m_control_queue->isDestroyed());
        RM_LOGDEBUG("[Engine] ~RmPlaybackEngine destroyed\n");
    }

    // It takes about 20 us on Windows
    void postToControlThread(std::function<void()> task) {
        m_control_queue->addOperation(std::move(task));
    }

public:
    void init() {
        // Init pools and queues
        m_packet_pool = make_shared_ptr<RmAVPacketPool>(RM_DEFAULT_AVPACKET_POOL_SIZE);
        m_frame_pool = make_shared_ptr<RmAVFramePool>(RM_DEFAULT_AVFRAME_POOL_SIZE);
        m_audio_pkt_queue.init(RM_DEFAULT_AUDIO_PACKET_QUEUE_SIZE, m_packet_pool, &m_read_mutex, &m_read_cond);
        m_video_pkt_queue.init(RM_DEFAULT_AUDIO_PACKET_QUEUE_SIZE, m_packet_pool, &m_read_mutex, &m_read_cond);
        m_video_frame_queue.init(RM_DEFAULT_VIDEO_FRAME_QUEUE_SIZE, m_frame_pool);

        // Init pipeline
        _initPipeline();

        // Init work op-queues
        m_control_queue = OperationQueue::createShared(1, ThreadPriority::Normal, "RmPlaybackControlQueue");
        m_timer_queue = OperationQueue::createShared(1, ThreadPriority::Low, "RmPlaybackTimerQueue");

    }

    void quit() {
        postToControlThread([sp = shared_from_this()]{
            sp->m_control_queue->destroy();
            sp->m_timer_queue->destroy();
        });
    }

    void open(RmOpenOptions opts) {
        _async_open(std::move(opts));
    }

    void close() {
        _async_close(RmCloseError{ RM_CLOSE_REASON_USER_ABORT, 0 });
    }

    void play() {
        postToControlThread([sp = shared_from_this()]{
            sp->_pause(false);
        });
    }

    void pause() {
        postToControlThread([sp = shared_from_this()]{
            sp->_pause(true);
        });
    }

    // Controls the overall pipeline state to prevent hardware decoding or
    // background execution issues on mobile platforms (e.g., iOS/Android).
    // Call suspend() before entering background, and resume() upon 
    // returning to foreground.
    void suspend() {
        postToControlThread([sp = shared_from_this()]{
            sp->_suspend(true);
        });
    }

    void resume() {
        postToControlThread([sp = shared_from_this()]{
            sp->_suspend(false);
        });
    }

    void seek(int64_t target_pos_us) {
        postToControlThread([sp = shared_from_this(), target_pos_us]{
            sp->_seek(target_pos_us);
        });
    }

    void seekToOffset(int64_t offset_us) {
        postToControlThread([sp = shared_from_this(), offset_us]{
            sp->_seekToOffset(offset_us);
        });
    }

#ifdef RM_OS_ANDROID
    void rebuildVideoDecoder(jobject surface) {
        jobject new_surface = acquireGlobalObjectRef(surface);

        postToControlThread([sp = shared_from_this(), new_surface]() mutable {
            {
                std::lock_guard<std::mutex> lock(sp->m_data_mutex);
                sp->m_options.platform_opts.setAndroidSurface(new_surface);
            }
            sp->m_video_decoder.rebuild(new_surface);

            releaseGlobalObjectRef(new_surface);
        });
    }
#else
    void rebuildVideoDecoder() {
        postToControlThread([sp = shared_from_this()]{
            sp->m_video_decoder.rebuild();
        });
    }
#endif

    // 1000 = 1.0x
    void setSpeed(int32_t speed) {
        postToControlThread([sp = shared_from_this(), speed]{
            sp->_setSpeed(speed);
        });
    }

    // 0-100
    int32_t getSpeed() const {
        return m_clock.getSpeed();
    }

    void setVolume(int32_t val) {
        postToControlThread([sp = shared_from_this(), val]{
            sp->_setVolume(val);
        });
    }

    int32_t getVolume() {
        return m_audio_renderer.getVolume();
    }

    int64_t getDuration() {
        RmStreamInfo stream_info = getStreamInfo();
        if (stream_info.duration > 0 && stream_info.duration != AV_NOPTS_VALUE) {
            return stream_info.duration;
        }

        int64_t video_duration_us = 0;
        int64_t audio_duration_us = 0;

        if (stream_info.hasVideo() &&
            stream_info.video.duration > 0
            && stream_info.video.duration != AV_NOPTS_VALUE
            && isTimebaseValid(stream_info.video.time_base)) {
            video_duration_us = av_rescale_q(stream_info.video.duration,
                stream_info.video.time_base,AV_TIME_BASE_Q);
        }

        if (stream_info.hasAudio()
            && stream_info.audio.duration > 0
            && stream_info.audio.duration != AV_NOPTS_VALUE
            && isTimebaseValid(stream_info.audio.time_base)) {
            audio_duration_us = av_rescale_q(stream_info.audio.duration,
                stream_info.audio.time_base, AV_TIME_BASE_Q);
        }

        int64_t max_duration = (std::max)(video_duration_us, audio_duration_us);
        if (max_duration > 0) {
            return max_duration;
        }

        return 0;
    }

    int64_t getCurrentPlaybackTime() {
        int64_t duration = getDuration();
        int64_t current_pos = m_clock.getSyncClock();
        
        if (current_pos == AV_NOPTS_VALUE || current_pos < 0) {
            current_pos = 0;
        }
        if (duration > 0 && current_pos > duration) {
            current_pos = duration;
        }

        return current_pos;
    }

    int64_t getBufferedDuration() {
        return m_demuxer.getBufferedDuration();
    }

    RmStreamInfo getStreamInfo() {
        std::lock_guard<std::mutex> lock(m_data_mutex);
        return m_stream_info;
    }

    int64_t getSyncClock() {
        return m_clock.getSyncClock();
    }

    RmOpenOptions getOpenOptions() {
        std::lock_guard<std::mutex> lock(m_data_mutex);
        return m_options;
    }

    // It means ready to play
    bool isOpened() {
        return m_stream_state == RM_STREAM_OPENED;
    }
    
    bool isPlaying() {
        return !m_paused;
    }

    bool isSuspended() {
        return m_suspended.load();
    }

    bool isSeeking() {
        bool seeking = m_demuxer.isSeeking();
        seeking = seeking || m_video_decoder.isSeeking();
        seeking = seeking || m_audio_decoder.isSeeking();

        return seeking;
    }
    
    bool isSeekable() {
        return isStreamSeekable(getStreamInfo());
    }
    
    bool isBuffering() {
        return m_demuxer.isBuffering();
    }

    bool isPlaybackFinished() {
        if (!m_demuxer.isEofReached() || !m_demuxer.isLocalQueueEmpty()) {
            return false;
        }

        bool video_empty = (m_video_pkt_queue.empty() && m_video_frame_queue.empty());
        bool audio_empty = (m_audio_pkt_queue.empty() && m_audio_buffer.empty());

        return video_empty && audio_empty;
    }

    size_t getDebugRuntimeInfo(char* data, size_t len) {
        std::string info = "";
        RmOpenOptions opts;

        {
            std::lock_guard<std::mutex> lock(m_data_mutex);
            opts = m_options;
        }

        // State
        info += format_str("State:"
            "\n  -> Info1: stream_state = %s, suspended = %d, paused = %d, volume = %d%%, sid = %lld"
            "\n  -> Info2: is_seeking = %d, is_seek_pending = %d, local_queue_empty = %d, is_eof = %d, playback_finished = %d",
            streamStateString(m_stream_state.load()),
            m_suspended.load(),
            m_paused.load(),
            m_audio_renderer.getVolume(),
            m_session_id.load(),
            m_demuxer.isSeeking(),
            m_demuxer.isSeekPending(),
            m_demuxer.isLocalQueueEmpty(),
            m_demuxer.isEofReached(),
            isPlaybackFinished() );

        // Clock
        info += format_str("\nClock:"
            "\n  -> Info: type = %s, sync_clock = %lld us, speed = %d",
            m_clock.isSyncAudioMaster() ? "AudioMaster" : "VideoMaster",
            m_clock.getSyncClock(), m_clock.getSpeed());

        // Queues
        info += format_str("\nQueues:"
            "\n  -> Audio Pkt Queue : size = %zu, duration = %lld us, byte_size = %zu bytes"
            "\n  -> Video Pkt Queue : size = %zu, duration = %lld us, byte_size = %zu bytes"
            "\n  -> Video Frame Q   : size = %zu, max_size = %zu"
            "\n  -> Audio Buffer    : size = %zu bytes, capacity: %zu bytes, real_capacity: %zu bytes, duration = %lld us",
            m_audio_pkt_queue.size(), m_audio_pkt_queue.duration(), m_audio_pkt_queue.byte_size(),
            m_video_pkt_queue.size(), m_video_pkt_queue.duration(), m_video_pkt_queue.byte_size(),
            m_video_frame_queue.size(), m_video_frame_queue.max_size(),
            m_audio_buffer.size(), m_audio_buffer.capacity(), m_audio_buffer.real_capacity(), m_audio_buffer.duration());

        // Stream
        RmStreamInfo stream_info = getStreamInfo();
        info = info + "\n" + debugStreamInfo(stream_info);
        info = info + "\n" + debugOpenOptionsInfo(opts);

        // Copy to output buffer
        size_t copy_len = copy_str_to_cbuffer(info, data, len);

        return copy_len;
    }

public: // Event callbacks
    void setOnStreamOpened(RmStreamOpenedCallback cb) {
        m_event_handler.stream_opened_cb = std::move(cb);
    }

    void setOnStreamClosed(RmStreamClosedCallback cb) {
        m_event_handler.stream_closed_cb = std::move(cb);
    }

    void setOnPlayStateChanged(RmPlayStateChangedCallback cb) {
        m_event_handler.play_state_changed_cb = std::move(cb);
    }

    void setOnBufferingStarted(RmBufferingStartedCallback cb) {
        m_event_handler.buffering_started_cb = std::move(cb);
    }

    void setOnBufferingFinished(RmBufferingFinishedCallback cb) {
        m_event_handler.buffering_finished_cb = std::move(cb);
    }

    void setOnBufferingProgress(RmBufferingProgressCallback cb) {
        m_event_handler.buffering_progress_cb = std::move(cb);
    }

    void setOnSeekStarted(RmSeekStartedCallback cb) {
        m_event_handler.seek_started_cb = std::move(cb);
    }

    void setOnSeekFinished(RmSeekFinishedCallback cb) {
        m_event_handler.seek_finished_cb = std::move(cb);
    }

    void setOnVideoRenderedFrame(RmVideoRenderedFrameCallback cb) {
        m_event_handler.video_rendered_frame_cb = std::move(cb);
    }

    void setOnPlaybackFinished(RmPlaybackFinishedCallback cb) {
        m_event_handler.playback_finished_cb = std::move(cb);
    }

    void setOnPositionChanged(RmPositionChangedCallback cb) {
        m_event_handler.position_changed_cb = std::move(cb);
    }

    void setOnPlaybackWarning(RmPlaybackWarningCallback cb) {
        m_event_handler.playback_warning_cb = std::move(cb);
    }

private:
    RmPlaybackEngine() = default;

    void _initPipeline() {
        // Init pipeline
        m_demuxer.init(&m_event_handler, &m_audio_pkt_queue, &m_video_pkt_queue, 
            &m_read_mutex, &m_read_cond, m_packet_pool);

        m_audio_decoder.init(&m_audio_pkt_queue, &m_audio_buffer);
        m_audio_renderer.init(&m_audio_buffer, &m_clock);
        m_video_decoder.init(&m_video_pkt_queue, &m_video_frame_queue);
        m_video_renderer.init(&m_video_frame_queue, &m_clock, &m_event_handler);

        // Setup demuxer callback
        m_demuxer.setContinueOpeningCallback(RmContinueOpeningCallback(this, 
            [](void** userdata, const RmOpenParams& open_params,
                bool success, AVFormatContext* fmt_ctx, const RmStreamInfo& stream_info) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine) {
                return engine->_continueOpening(open_params, success, fmt_ctx, stream_info);
            }
            return false;
        }));

        m_demuxer.setPlaybackTimeCallback(RmPlaybackTimeCallback(this,
            [](void** userdata) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine) {
                return engine->getCurrentPlaybackTime();
            }
            return int64_t(0);
        }));

        m_demuxer.setCheckPlaybackFinishCallback(RmBoolCallback(this,
            [](void** userdata) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);

            if (engine && engine->isPlaybackFinished()) {
                if (engine->m_playback_finished_notified_serial != engine->m_playback_finished_serial) {
                    engine->m_playback_finished_notified_serial = engine->m_playback_finished_serial.load();
                    engine->_playbackFinished();
                    return true;
                }
            }

            return false;
        }));

        m_demuxer.setCheckPipelineEmptyCallback(RmCheckPipelineEmptyCallback(this,
            [](void** userdata, const RmStreamInfo& stream_info) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine == nullptr) {
                return true;
            }
            
            bool empty = false;
            bool has_audio = stream_info.hasAudio();
            bool has_video = stream_info.hasVideo();

            if (has_audio && has_video) {
                empty = engine->m_video_pkt_queue.empty() && engine->m_audio_pkt_queue.empty();
                empty = empty && engine->m_audio_buffer.empty();
            } else if (has_audio) {
                empty = engine->m_audio_pkt_queue.empty() && engine->m_audio_buffer.empty();
            } else if (has_video) {
                empty = engine->m_video_pkt_queue.empty() && engine->m_video_frame_queue.empty();
            }

            return empty;
        }));

        m_demuxer.setSeekDoneCallback(RmDemuxerSeekDoneCallback(this, 
            [](void** userdata, int64_t target_pos, bool success) {
            // Called on work thread of demuxer
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine == nullptr) {
                return;
            }
            if (!success) {
                if (engine->m_event_handler.seek_finished_cb) {
                    engine->m_event_handler.seek_finished_cb(target_pos, false);
                }
                return;
            }

            RM_LOGINFO("[Engine] Demuxer seek completed at %.2f s, starting to catch up the target frame\n", 
                us2sec(target_pos));

            RmStreamInfo stream_info = engine->getStreamInfo();
            if (!stream_info.hasMedia()) {
                RM_LOGWARN("[Engine] Stream info is empty (maybe closed), abort seek to %.2f s\n",
                    us2sec(target_pos));

                engine->m_demuxer.completePendingSeek(false);
                if (engine->m_event_handler.seek_finished_cb) {
                    engine->m_event_handler.seek_finished_cb(target_pos, false);
                }
                return;
            }

            // Clear queues and buffer
            engine->m_video_pkt_queue.clear();
            engine->m_audio_pkt_queue.clear();
            engine->m_video_frame_queue.clear();
            engine->m_audio_buffer.clear();

            // Update sync clock
            int64_t target_clock_pts = target_pos;
            target_clock_pts = std::max<int64_t>(0, target_clock_pts);
            engine->m_clock.setSyncClock(target_clock_pts);

            // Push seek packet into queue
            if (stream_info.hasVideo()) {
                AVPacket* pkt = allocPlaceholderPacket(engine->m_video_pkt_queue.pool(), 
                    stream_info.video_stream_idx, RM_BUFFERTYPE_SEEK);
                pkt->pts = target_pos;
                engine->m_video_pkt_queue.push(pkt);
            }
            if (stream_info.hasAudio()) {
                AVPacket* pkt = allocPlaceholderPacket(engine->m_audio_pkt_queue.pool(), 
                    stream_info.audio_stream_idx, RM_BUFFERTYPE_SEEK);
                pkt->pts = target_pos;
                engine->m_audio_pkt_queue.push(pkt);
            }

            // Wake up decoders to begin catching up to the target frame.
            if (stream_info.hasVideo()) {
                engine->m_video_decoder.wakeup();
            }
            if (stream_info.hasAudio()) {
                engine->m_audio_decoder.wakeup();
            }

            engine->m_playback_finished_serial++;
        }));

        // Setup seek callback
        RmDecoderSeekDoneCallback decoder_seek_done_cb(this, 
            [](void** userdata, RmMediaType type, int64_t target_pos, bool success) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine == nullptr) {
                return;
            }
            if (!success) {
                RM_LOGERROR("[Engine] %s decoder seek-catch-up done, failed to seek to %.2f s\n",
                    mediaTypeString(type), us2sec(target_pos));

                // Check for seek errors and recover from them
                if (!engine->isSeeking() && engine->m_demuxer.isSeekPending()) {
                    RM_LOGERROR("[Engine] Seek to %.2f completed while demuxer still awaiting results, error occurred.\n",
                        us2sec(target_pos));
                    engine->m_demuxer.completePendingSeek(false);
                    if (engine->m_event_handler.seek_finished_cb) {
                        engine->m_event_handler.seek_finished_cb(target_pos, false);
                    }
                }
                return;
            }

            RM_LOGINFO("[Engine] %s decoder seek-catch-up done, target_pos = %.2f s\n",
                mediaTypeString(type), us2sec(target_pos));

            if (!engine->isSeeking() && engine->m_demuxer.isSeekPending()) {
                engine->m_demuxer.completePendingSeek(true);
                if (engine->m_event_handler.seek_finished_cb) {
                    engine->m_event_handler.seek_finished_cb(target_pos, true);
                }
                RM_LOGINFO("[Engine] Seek finished, seek to %.2f s successfully\n", us2sec(target_pos));
            }
        });

        m_audio_decoder.setSeekDoneCallback(decoder_seek_done_cb);
        m_video_decoder.setSeekDoneCallback(decoder_seek_done_cb);
        
        // Setup show debug info callback
        RmVoidCallback show_debug_info_cb(this, [](void** userdata) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine) {
                std::string str;
                str.resize(1024 * 1024);
                engine->getDebugRuntimeInfo(const_cast<char*>(str.data()), str.size());
                RM_LOGINFO("[Engine] [DebugInfo]:\n%s\n", str.c_str());
            }
        });

        m_demuxer.setShowDebugInfoCallback(show_debug_info_cb);
        m_audio_decoder.setShowDebugInfoCallback(show_debug_info_cb);
        m_audio_renderer.setShowDebugInfoCallback(show_debug_info_cb);
        m_video_decoder.setShowDebugInfoCallback(show_debug_info_cb);
        m_video_renderer.setShowDebugInfoCallback(show_debug_info_cb);

        // Setup close pipeline callback
        RmClosePipelineCallback close_pipeline_cb(this, 
            [](void** userdata, uint64_t session_id, RmCloseError error) {
            RmPlaybackEngine* engine = (RmPlaybackEngine*)(userdata[0]);
            if (engine == nullptr) {
                return;
            }

            engine->postToControlThread([engine = engine->shared_from_this(), session_id, error]() {
                uint64_t sid_before_close = engine->m_session_id.load();
                RmStreamState state_before_close = engine->m_stream_state.load();
                RmOpenOptions opts = engine->getOpenOptions();
                opts.seek_pos = engine->getCurrentPlaybackTime();
                opts.auto_play = engine->isPlaying();

                RM_LOGERROR("[Engine] About to close pipeline, reason = %s, code = %d, state = %s sid = %llu, session_id =%llu, auto_reconnect = %d\n",
                    closeReasonString(error.reason), error.error_code,  streamStateString(state_before_close), sid_before_close, session_id, opts.auto_reconnect);

                engine->_close(error);

                if (error.reason == RM_CLOSE_REASON_NETWORK_ERROR
                    && opts.auto_reconnect
                    && sid_before_close == session_id
                    && state_before_close == RM_STREAM_OPENED
                    && engine->m_stream_state.load() == RM_STREAM_CLOSED
                    && isOpenOptionValid(opts) ) {

                    RM_LOGINFO("[Engine] Reconnect stream, sid = %llu, seek_pos = %lld us, auto_play = %d\n",
                        session_id, opts.seek_pos, opts.auto_play);
                    engine->_open(opts);
                }
            });
        });

        m_demuxer.setClosePipelineCallback(close_pipeline_cb);
        m_audio_decoder.setClosePipelineCallback(close_pipeline_cb);
        m_audio_renderer.setClosePipelineCallback(close_pipeline_cb);
        m_video_decoder.setClosePipelineCallback(close_pipeline_cb);
        m_video_renderer.setClosePipelineCallback(close_pipeline_cb);
    }

    void _async_open(RmOpenOptions opts) {
        postToControlThread([sp = shared_from_this(), opts = std::move(opts)]{
            sp->_open(std::move(opts));
        });
    }

    void _open(RmOpenOptions opts) {
        if (m_stream_state != RM_STREAM_CLOSED) {
            RM_LOGERROR("[Engine] Cannot open while state is %s\n", 
                streamStateString(m_stream_state.load()));
            return;
        }
        if (!isOpenOptionValid(opts)) {
            RM_LOGERROR("[Engine] Cannot open with invalid params: \n%s\n",
                debugOpenOptionsInfo(opts).c_str() );
            _handleOpenFailed(RM_OPEN_ERROR_INVALID_PARAMS);
            return;
        }

        // Start to open stream
        RM_LOGINFO("[Engine] Start to open stream, session_id = %llu, url = %s\n", m_session_id.load(), opts.url.c_str());
        RM_LOGINFO("[Engine] Open options: \n%s\n", debugOpenOptionsInfo(opts).c_str());

        _updateOpenStreamState(RM_STREAM_OPENING);

        RmOpenParams open_params;
        open_params.start_time = now_time_ms();
        open_params.session_id = m_session_id;
        open_params.opts = std::move(opts);
        
        {
            std::lock_guard<std::mutex> lock(m_data_mutex);
            m_options = open_params.opts;
        }

        m_video_pkt_queue.clear();
        m_audio_pkt_queue.clear();
        m_video_frame_queue.clear();
        m_audio_buffer.clear();

        m_demuxer.open(open_params);
    }

    void _async_close(RmCloseError error) {
        postToControlThread([sp = shared_from_this(), error]{
            sp->_close(error);
        });
    }

    // Close the stream
    // `close` is always called from the controlling thread; It is safe to call `close` 
    // at any time (even before `open` has been called) and to call it multiple times.
    void _close(RmCloseError error) {
        bool opened = isOpened();
        int64_t start_time = now_time_ms();
        int64_t current_pos = getCurrentPlaybackTime();

        RM_LOGINFO("[Engine] Start close engine, session_id = %llu, reason = %s, code = %d, opened = %d\n", 
            m_session_id.load(), closeReasonString(error.reason), error.error_code, opened);
        
        ++m_session_id;
        _updateCloseStreamState(RM_STREAM_CLOSING, error, opened);

        m_audio_pkt_queue.stop();
        m_video_pkt_queue.stop();
        m_video_frame_queue.stop();
        m_audio_buffer.stop();

        // Demuxer must be closed first, Otherwise, closing the engine 
        // while it is in the process of opening will cause a crash.
        m_demuxer.close();
        m_video_decoder.close();
        m_video_renderer.close();
        m_audio_renderer.close();
        m_audio_decoder.close();

        m_audio_pkt_queue.clear();
        m_video_pkt_queue.clear();
        m_video_frame_queue.clear();
        m_audio_buffer.clear();
        m_clock.reset();

        // Reset params
        m_paused = false;
        m_playback_finished_serial = 0;
        m_playback_finished_notified_serial = -1;

        {
            std::lock_guard<std::mutex> lock(m_data_mutex);
            m_options = RmOpenOptions();
            m_stream_info.reset();
        }

        _updateCloseStreamState(RM_STREAM_CLOSED, error, opened);

        RM_LOGINFO("[Engine] Engine closed, reason = %s, code = %d, opened = %d, cost = %lld ms\n",
            closeReasonString(error.reason), error.error_code, opened, now_time_ms() - start_time);
        
        if (m_packet_pool->available_size() < m_packet_pool->capacity()
            || m_frame_pool->available_size() < m_frame_pool->capacity()) {
            RM_LOGERROR("[Engine] Pool leaks detected, pkt_pool = %d/%d, frame_pool = %d/%d\n",
                m_packet_pool->available_size(), m_packet_pool->capacity(),
                m_frame_pool->available_size(), m_frame_pool->capacity());
        }
    }

    void _seek(int64_t target_pos) {
        if (!isOpened()) {
            RM_LOGERROR("[Engine] Cannot seek while stream is not opened\n");
            return;
        }
        if(!isSeekable()) {
            RM_LOGERROR("[Engine] Cannot seek while stream is not seekable\n");
            return;
        }
        if (isSeeking()) {
            RM_LOGERROR("[Engine] Seek busy, ignore seeking to %.2f s\n", us2sec(target_pos));
            return;
        }

        int64_t fixed_target_pos = target_pos;
        int64_t duration = getDuration();
        if (fixed_target_pos < 0) {
            fixed_target_pos = 0;
        }
        if (duration > 0 && fixed_target_pos > duration) {
            fixed_target_pos = duration;
        }

        RM_LOGINFO("[Engine] Starting to seek %.3f s, fixed to %.3f s\n", us2sec(target_pos), us2sec(fixed_target_pos));

        bool started = m_demuxer.seek(fixed_target_pos);
        if (started) {
            if (m_event_handler.seek_started_cb) {
                m_event_handler.seek_started_cb(fixed_target_pos);
            }
            if (isPlaying()) {
                _startPositionTimer();
            }
        }
    }

    void _seekToOffset(int64_t offset_us) {
        int64_t current_pos = getCurrentPlaybackTime();
        if (current_pos < 0 || current_pos == AV_NOPTS_VALUE) {
            RM_LOGERROR("[Engine] Current playback time is invalid, pos = %lld us\n", current_pos);
            return;
        }

        _seek(current_pos + offset_us);
    }

    void _setSpeed(int32_t speed) {
        if (speed != m_clock.getSpeed()) {
            m_clock.setSpeed(speed);
            m_video_renderer.setSpeed(speed);
        }
    }

    void _setVolume(int32_t val) {
        m_audio_renderer.setVolume(val);
    }

    void _pause(bool paused) {
        m_paused = paused;

        m_clock.pause(paused);
        m_demuxer.pause(paused);
        m_audio_decoder.pause(paused);
        m_video_decoder.pause(paused);
        m_video_renderer.pause(paused);
        m_audio_renderer.pause(paused);

        if (m_event_handler.play_state_changed_cb) {
            m_event_handler.play_state_changed_cb(paused);
        }

        if (isPlaying()) {
            _startPositionTimer();
        }
    }

    void _suspend(bool suspended) {
        m_suspended = suspended;

        m_demuxer.suspend(suspended);
        m_audio_decoder.suspend(suspended);
        m_video_decoder.suspend(suspended);
        m_video_renderer.suspend(suspended);
        m_audio_renderer.suspend(suspended);
    }

    void _handleOpenFailed(RmOpenError error, int code = 0) {
        _async_close(RmCloseError{ RM_CLOSE_REASON_OPEN_FAILED, static_cast<int>(error) });
        if (m_event_handler.stream_opened_cb) {
            m_event_handler.stream_opened_cb(error, code);
        }
    }

    void _updateOpenStreamState(RmStreamState state) {
        if (state == m_stream_state) {
            return;
        }

        m_stream_state = state;
        if (state == RM_STREAM_OPENED && m_event_handler.stream_opened_cb) {
            m_event_handler.stream_opened_cb(RM_OPEN_ERROR_NONE, 0);
        }
    }

    void _updateCloseStreamState(RmStreamState state, RmCloseError error, bool opened) {
        if (state == m_stream_state) {
            return;
        }

        m_stream_state = state;
        if (state == RM_STREAM_CLOSED && opened && m_event_handler.stream_closed_cb) {
            m_event_handler.stream_closed_cb(error);
        }
    }

    void _notifyPlaybackProcess() {
        if (m_event_handler.position_changed_cb) {
            int64_t current_pos = getCurrentPlaybackTime();
            int64_t duration = getDuration();
            m_event_handler.position_changed_cb(current_pos, duration);
        }
    }

    void _startPositionTimer() {
        bool expected = false;
        if (!m_timer_active.compare_exchange_strong(expected, true)) {
            return;
        }

        m_timer_queue->addOperation([sp = shared_from_this()]{
            if (sp->isPlaying()) {
                sp->_notifyPlaybackProcess();
            }

            sp->m_timer_active = false;
            if (!sp->isPlaybackFinished()) {
                sp->_startPositionTimer();
            }
        }, RM_UPDATE_PROCESS_TIME_INTERVAL);
    }

    // Playback finished signal is always from demuxer
    void _playbackFinished() {
        RM_LOGINFO("[Engine] Playback finished\n");

        _notifyPlaybackProcess();

        if (m_event_handler.playback_finished_cb) {
            m_event_handler.playback_finished_cb();
        }
    }

    bool _continueOpening(const RmOpenParams& open_params,
        bool success, AVFormatContext* fmt_ctx, const RmStreamInfo& stream_info) {
        if (!success || fmt_ctx == nullptr) {
            _handleOpenFailed(RM_OPEN_ERROR_STREAM_OPEN_FAILED);
            return false; // Failed
        }

        auto has_video_stream = stream_info.hasVideo();
        auto has_audio_stream = stream_info.hasAudio();
        int nb_streams = static_cast<int>(fmt_ctx->nb_streams);

        {
            std::lock_guard<std::mutex> lock(m_data_mutex);
            m_stream_info = stream_info;
        }

        if ( (!has_video_stream && !has_audio_stream)
            || (has_video_stream && (stream_info.video_stream_idx < 0 || stream_info.video_stream_idx >= nb_streams))
            || (has_audio_stream && (stream_info.audio_stream_idx < 0 || stream_info.audio_stream_idx >= nb_streams))
            ) {
            _handleOpenFailed(RM_OPEN_ERROR_STREAM_OPEN_FAILED);
            return false; // Failed
        }

        // Init video decoder and renderer
        if (has_video_stream) {
            AVStream* stream = fmt_ctx->streams[stream_info.video_stream_idx];
            if (stream == nullptr || stream->codecpar == nullptr) {
                _handleOpenFailed(RM_OPEN_ERROR_INVALID_VIDEO_STREAM);
                return false;
            }

            m_video_pkt_queue.set_max_size(calcVideoPacketQueueSize(stream_info));
            m_video_frame_queue.set_max_size(calcVideoFrameQueueSize());

            // Open video decoder
            if (m_demuxer.isClosed() || !m_video_decoder.open(open_params, stream_info, stream->codecpar)) {
                RM_LOGERROR("[Engine] Cannot init video decoder\n");
                _handleOpenFailed(RM_OPEN_ERROR_VIDEO_DECODER_INIT_FAILED);
                return false; // Failed
            }

            // Open video renderer
            if (m_demuxer.isClosed() || !m_video_renderer.open(open_params, stream_info)) {
                RM_LOGERROR("[Engine] Cannot open video renderer\n");
                _handleOpenFailed(RM_OPEN_ERROR_VIDEO_RENDERER_INIT_FAILED);
                return false; // Failed
            }
        }

        // Init audio decoder and device
        if (has_audio_stream) {
            AVStream* stream = fmt_ctx->streams[stream_info.audio_stream_idx];
            if (stream == nullptr || stream->codecpar == nullptr) {
                _handleOpenFailed(RM_OPEN_ERROR_INVALID_AUDIO_STREAM);
                return false;
            }

            RmAudioSpec out_audio_spec;
            out_audio_spec.sample_rate = 44100;
            out_audio_spec.channels = RM_CHANNEL_STEREO;
            out_audio_spec.sample_fmt = AV_SAMPLE_FMT_S16;

            // Open the audio device
            if (m_demuxer.isClosed() || !m_audio_renderer.open(open_params, stream_info, out_audio_spec)) {
                RM_LOGERROR("[Engine] Cannot open audio device\n");
                _handleOpenFailed(RM_OPEN_ERROR_AUDIO_RENDERER_INIT_FAILED);
                return false; // Failed
            }

            m_audio_pkt_queue.set_max_size(calcAudioPacketQueueSize(stream_info));
            m_audio_buffer.set_capacity(calcAudioBufferSize(out_audio_spec, RM_DEFAULT_AUDIO_BUFFER_DURATION));

            // Open the audio decoder
            if (m_demuxer.isClosed() || !m_audio_decoder.open(open_params, stream_info, out_audio_spec, stream->codecpar)) {
                RM_LOGERROR("[Engine] Cannot init audio decoder\n");
                _handleOpenFailed(RM_OPEN_ERROR_AUDIO_DECODER_INIT_FAILED);
                return false; // Failed
            }
        }

        // Check demuxer is closed while opening
        if (m_demuxer.isClosed()) {
            _handleOpenFailed(RM_OPEN_ERROR_CLOSED_DURING_OPEN);
            return false; // Failed
        }

        // Success
        RM_LOGINFO("[Engine] Stream fully opened, cost = %lld ms\n", 
            now_time_ms() - open_params.start_time);
        
        // Setup sync clock
        if (has_audio_stream) {
            m_clock.setSyncClockType(RmClock::SYNC_AUDIO_MASTER);
        } else {
            m_clock.setSyncClockType(RmClock::SYNC_VIDEO_MASTER);
        }
        m_clock.reset();

        // Setup queues
        m_audio_pkt_queue.start();
        m_video_pkt_queue.start();
        m_video_frame_queue.start();
        m_audio_buffer.start();

        _updateOpenStreamState(RM_STREAM_OPENED);
        
        // Play if needed
        if (open_params.opts.auto_play) {
            play();
        } else {
            pause();
        }

        // Seek to pos
        if (open_params.opts.seek_pos > 0 && isStreamSeekable(stream_info)) {
            RM_LOGINFO("[Engine] Seek to pos <%lld> after opened\n", open_params.opts.seek_pos);
            seek(open_params.opts.seek_pos);
        }

        return true;
    }

private:
    std::shared_ptr<OperationQueue> m_control_queue;
    std::shared_ptr<RmAVPacketPool> m_packet_pool;
    std::shared_ptr<RmAVFramePool> m_frame_pool;
    RmPlaybackEventHandler m_event_handler;

    std::shared_ptr<OperationQueue> m_timer_queue;
    std::atomic<bool> m_timer_active{ false };

    std::mutex m_read_mutex;
    std::condition_variable m_read_cond;
    RmPacketQueue m_audio_pkt_queue;
    RmPacketQueue m_video_pkt_queue;
    RmFrameQueue  m_video_frame_queue;
    RmAudioBuffer m_audio_buffer{ 1024 * 1024 };

    RmClock m_clock;
    RmDemuxer m_demuxer;
    RmAudioDecoder m_audio_decoder;
    RmAudioRenderer m_audio_renderer;
    RmVideoDecoder m_video_decoder;
    RmVideoRenderer m_video_renderer;

    std::mutex m_data_mutex;
    RmOpenOptions m_options; // MT-access
    RmStreamInfo m_stream_info; // MT-access
    std::atomic<RmStreamState> m_stream_state{ RM_STREAM_CLOSED };
    std::atomic<bool> m_paused{ false };
    std::atomic<bool> m_suspended{ false };
    std::atomic<uint64_t> m_session_id{ 1 };

    // Playback finished
    std::atomic<int> m_playback_finished_serial { 0 };
    std::atomic<int> m_playback_finished_notified_serial{ -1 };
};

NAMESPACE_RIME_END
