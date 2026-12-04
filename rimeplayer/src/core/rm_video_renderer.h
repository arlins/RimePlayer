/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements audio-video synchronization and manages 
  the rendering of video frames.
 *******************************************************************/

#pragma once
#include <functional>
#include <thread>
#include <atomic>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <mutex>
#include "base/rm_types.h"
#include "base/rm_queue.h"
#include "base/rm_utils_av.h"
#include "rm_profiler.h"

NAMESPACE_RIME_BEGIN

class RmPresentationFramePool {
public:
    static AVFrame* acquire() {
        return framePool().acquire();
    }

    static void release(AVFrame*& frame) {
        framePool().release(frame);
    }

    static size_t available_size() {
        return framePool().available_size();
    }

    static size_t capacity() {
        return framePool().capacity();
    }

private:
    static RmAVFramePool& framePool() {
        static RmAVFramePool* inst = new RmAVFramePool(50);
        RM_LEAKY_SINGLETON_DEFINE(inst);
        return *inst;
    }
};

class RmVideoRenderer : public RmPipeline {
public:
    ~RmVideoRenderer() {
        if (m_running) {
            RM_LOGERROR("[VRenderer] Not closed before destruction\n");
            close();
        }
        RM_LOGINFO("[VRenderer] ~RmVideoRenderer destroyed\n");
    }

    void init(RmFrameQueue* frame_queue, RmClock* clock, RmPlaybackEventHandler* event_handler) {
        m_video_frame_queue = frame_queue;
        m_clock = clock;
        m_event_handler = event_handler;
    }

public:
    bool open(const RmOpenParams& open_params, const RmStreamInfo& stream_info) {
        if ( (!stream_info.hasAudio() && !stream_info.hasVideo())
            || !m_video_frame_queue 
            || !m_clock
            || !m_event_handler ) {
            RM_LOGERROR("[VRenderer] Failed to open, params are invalid\n");
            return false;
        }
        if (m_thread.joinable()) {
            RM_LOGERROR("[VRenderer] Failed to open: work thread <%s> is running\n",
                thread_id_str(m_thread.get_id()).c_str());
            return false;
        }

        // Success
        int64_t open_start_time = now_time_ms();
        reset();

        // Setup frame rate
        int frame_rate = RM_DEFAULT_FRAME_RATE;
        if (stream_info.video.framerate.num > 0 && stream_info.video.framerate.den > 0) {
            frame_rate = stream_info.video.framerate.num / stream_info.video.framerate.den;
        } else if (stream_info.video.avg_frame_rate.num > 0 && stream_info.video.avg_frame_rate.den > 0) {
            frame_rate = stream_info.video.avg_frame_rate.num / stream_info.video.avg_frame_rate.den;
        }

        const int64_t MIN_BASE_FRAME_DURATION_US = 1000000 / 240; // 240fps
        const int64_t MAX_BASE_FRAME_DURATION_US = 1000000; // 1fps
        if (frame_rate > 0) {
            m_base_frame_duration = RM_TIME_BASE_US / frame_rate;
        } else {
            m_base_frame_duration = RM_DEFAULT_VIDEO_FRAME_DURATION;
        }
        if (m_base_frame_duration < MIN_BASE_FRAME_DURATION_US 
            || m_base_frame_duration > MAX_BASE_FRAME_DURATION_US) {
            RM_LOGERROR("[VRenderer] Invalid base frame duration (%lld us), adjust to default\n", 
                static_cast<long long>(m_base_frame_duration));
            m_base_frame_duration = RM_DEFAULT_VIDEO_FRAME_DURATION;
        }

        m_session_id = open_params.session_id;
        m_active = true;
        m_running = true;
        m_paused = false;
        m_opened = true;

        // Start renderer thread
        m_thread = std::thread(&RmVideoRenderer::videoRenderLoop, this);
        RM_LOGINFO("[VRenderer] Renderer opened, thread = %s, base_frame_rate = %d, cost = %lld ms\n", 
            thread_id_str(m_thread.get_id()).c_str(), frame_rate, now_time_ms() - open_start_time);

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
        RM_LOGINFO("[VRenderer] VRenderer closed, cost = %lld ms\n", now_time_ms() - start_time);
    }

    void pause(bool paused) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[VRenderer] Pause renderer, old = %d, new = %d\n", m_paused.load(), paused);
        bool old_paused = m_paused.load();
        if (old_paused != paused ) { 
            m_prev_frame_pts = AV_NOPTS_VALUE;
        }

        m_paused = paused;
        wakeup();
    }

    void suspend(bool suspended) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[VRenderer] Suspend renderer, old = %d, new = %d\n", m_suspended.load(), suspended);
        m_suspended = suspended;
        wakeup();
    }

    void setSpeed(int32_t speed) {
        m_prev_frame_pts = AV_NOPTS_VALUE;
        wakeup();
    }

private:
    int64_t calcDisplayDuration(int64_t frame_pts, int64_t frame_duration, int64_t next_frame_pts) {
        const int64_t valid_threshold = 1000; // 1ms

        if (frame_pts >= 0 && next_frame_pts >= 0 && next_frame_pts > frame_pts) {
            int64_t duration = next_frame_pts - frame_pts;
            if (duration >= valid_threshold) {
                return duration;
            }
        }
        if (frame_duration >= valid_threshold) {
            return frame_duration;
        }
        if (m_base_frame_duration >= valid_threshold) {
            return m_base_frame_duration;
        }

        return RM_DEFAULT_VIDEO_FRAME_DURATION;
    }

    int64_t adjustDisplayDuration(int64_t base_duration, int64_t clock_diff) {
        int64_t adjusted_duration = base_duration;
        int32_t speed = m_clock->getSpeed();
        double scale = 1.0; // 500 = 0.5
        if (speed > 0) {
            scale = speed_scale_i2d(speed);
        }

        int64_t sync_threshold = int64_t(20 * 1000 / scale);
        sync_threshold = std::max<int64_t>(5 * 1000, sync_threshold);

        // clock_diff = video_clock - audio_clock
        if (clock_diff >= sync_threshold) { // [sync_threshold, +Q]
            // Video >> audio: The video is far ahead; adjust the duration to 0.
            adjusted_duration = int64_t(0.1* base_duration);
        } else if (clock_diff > 0 && clock_diff < sync_threshold) { // [0, sync_threshold]
            // Video > audio: The video is a bit ahead; shorten its duration.
            adjusted_duration = std::max<int64_t>(0, base_duration - clock_diff);
        } else if (clock_diff <= -sync_threshold) { // [-Q, -sync_threshold]
            // Video << audio: Video lags significantly behind; increase the duration.
            adjusted_duration = base_duration - clock_diff / 2;
        } else if (clock_diff < 0 && clock_diff > -sync_threshold) { // [-sync_threshold, 0]
            // Video < audio: The video is a bit short, increase its duration.
            adjusted_duration = base_duration - clock_diff / 4;
        }

        adjusted_duration = std::min<int64_t>(adjusted_duration, 2 * base_duration);
        adjusted_duration = std::max<int64_t>(adjusted_duration, 0);

        return adjusted_duration;
    }

    int64_t videoClock() {
        if (m_prev_frame_pts != AV_NOPTS_VALUE) {
            if (m_prev_frame_display_time <= 0) {
                return m_prev_frame_pts;
            } else {
                int64_t elapsed = now_time_us() - m_prev_frame_display_time;
                int64_t speed = m_clock->getSpeed();
                if (speed > 0) {
                    elapsed = (elapsed * speed) / RM_SPEED_UNIT;
                }

                return m_prev_frame_pts + elapsed;
            }
        } 

        return 0;
    }

    void videoRenderLoop() {
        RM_LOGINFO("[VRenderer] Enter loop\n");

        while (m_running) {
            if (m_suspended.load()) {
                wait_for(RM_SUSPEND_SLEEP_TIME);
                continue; // Suspended
            }

            // Peek current and next frame.
            RmFrame current_frame, next_frame;
            bool has_frame = false, has_next_frame = false;
            m_video_frame_queue->peek(has_frame, has_next_frame, current_frame, next_frame);
            
            if (!has_frame) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue; // No frame
            }

            RmBufferType current_frame_type = RM_BUFFERTYPE_NORMAL;
            if (current_frame.userdata) {
                AVFrame* avframe = (AVFrame*)current_frame.userdata;
                current_frame_type = opaqueToBufferType(avframe->opaque);
            }

            // Receive seek frame
            if (current_frame_type == RM_BUFFERTYPE_SEEK) {
                RM_LOGINFO("[VRenderer] Receive seek frame\n");
                m_prev_frame_pts = AV_NOPTS_VALUE;

                AVFrame* avframe = nullptr;
                if (m_video_frame_queue->pop(avframe, 0) && avframe) {
                    m_video_frame_queue->release(avframe);
                }
                continue;
            }

            // Receive catch-up frame, it should be display whatever
            bool is_catchup_frame = (current_frame_type == RM_BUFFERTYPE_CATCHUP);
            if (is_catchup_frame) {
                RM_LOGINFO("[VRenderer] Receive seek catch-up frame\n");
            }

            // Pause
            if (m_paused && !is_catchup_frame) {
                wait_for(RM_PAUSE_SLEEP_TIME);
                continue;
            }

            // Reset prev frame time
            if (m_prev_frame_pts == AV_NOPTS_VALUE) {
                if (m_clock->isSyncVideoMaster()) {
                    m_prev_frame_pts = current_frame.pts;
                    m_prev_frame_duration = m_base_frame_duration;
                    m_prev_frame_display_time = now_time_us();
                    m_clock->setSyncClock(m_prev_frame_pts);
                } else {
                    m_prev_frame_pts = current_frame.pts;
                    m_prev_frame_duration = m_base_frame_duration;
                    m_prev_frame_display_time = now_time_us();
                }
            }

            int64_t current_time = 0;
            if (m_clock->isSyncVideoMaster()) {
                current_time = videoClock();
            } else {
                current_time = m_clock->getSyncClock();
            }

            // Calculate and adjust display duration of prev frame
            int64_t clock_diff = videoClock() - current_time;
            int64_t base_duration = calcDisplayDuration(m_prev_frame_pts, m_prev_frame_duration, current_frame.pts);
            int64_t adjusted_duration = base_duration;

            if (!m_clock->isSyncVideoMaster()) {
                adjusted_duration = adjustDisplayDuration(adjusted_duration, clock_diff);
            }

            // Check whether to continue displaying prev frame
            int64_t target_display_time = m_prev_frame_pts + adjusted_duration;

            if (current_time < target_display_time && !is_catchup_frame) {
                int64_t sleep_us = target_display_time - current_time;
                wait_for(static_cast<int>(std::min<int64_t>(sleep_us / 1000, 10)));
                continue; // Continue displaying prev frame
            }

            // Time to show current frame
            // If time to show next frame, drop current frame
            bool should_drop_current_frame = false;
            if (has_next_frame && !is_catchup_frame) {
                int64_t current_frame_base_duration = calcDisplayDuration(current_frame.pts, current_frame.duration, next_frame.pts);
                int64_t next_frame_target_display_time = target_display_time + current_frame_base_duration;

                if (current_time > next_frame_target_display_time) {
                    should_drop_current_frame = true;
                }
            }

            // Pop current frame to drop or render
            AVFrame* avframe = nullptr;
            bool success = m_video_frame_queue->pop(avframe, 0);

            if (success && avframe) {
                m_prev_frame_pts = current_frame.pts;
                m_prev_frame_duration = current_frame.duration;
                m_prev_frame_display_time = now_time_us();
                if (m_clock->isSyncVideoMaster()) {
                    m_clock->setSyncClock(m_prev_frame_pts);
                }

                // If a major lag occurred, we reset the pts
                if (current_time - m_prev_frame_pts > 1 * 1000 * 1000) {
                    RM_LOGERROR("[VRenderer] Reset prev frame pts for a major lag event\n");
                    m_prev_frame_pts = AV_NOPTS_VALUE;
                }

                if (should_drop_current_frame) {
                    // Drop the frame
                    RM_LOGERROR("[VRenderer] Drop frame\n");
#if defined(RM_OS_ANDROID)
                    RmVideoFrame drop_frame(avframe, nullptr);
                    if (drop_frame.is_hw_mediacodec_frame()) {
                        releaseHwMediaCodecBuffer(drop_frame.hw_mediacodec_buffer(), false);
                    }
#endif
                } else {
                    // Notify to render the video frame
                    if (m_event_handler->video_rendered_frame_cb) {
                        AVFrame* present_avframe = RmPresentationFramePool::acquire();
                        if (present_avframe) {
                            av_frame_move_ref(present_avframe, avframe);
                            RmVideoFrame video_frame(present_avframe, RmPresentationFramePool::release);

#if defined(RM_OS_ANDROID)
                            if (video_frame.is_hw_mediacodec_frame()) {
                                releaseHwMediaCodecBuffer(video_frame.hw_mediacodec_buffer(), true);
                            }
#endif
                            m_event_handler->video_rendered_frame_cb(std::move(video_frame));
                        }
                    }

                    // Evaluate the renderer
                    RmEvaluateVideoRenderer(m_base_frame_duration, clock_diff, m_clock->getSpeed());
                }

                m_video_frame_queue->release(avframe);
            } // pop

        } // while

        RM_LOGINFO("[VRenderer] Quit loop\n");
    }

    void reset() {
        resetBaseParams();

        m_base_frame_duration = RM_DEFAULT_VIDEO_FRAME_DURATION;
        m_prev_frame_pts = AV_NOPTS_VALUE;
        m_prev_frame_duration = 0;
        m_prev_frame_display_time = 0;
    }

    void wakeup() {
        m_event_cond.notify_all();
    }

    void wait_for(int ms) {
        std::unique_lock<std::mutex> lock(m_event_mutex);
        m_event_cond.wait_for(lock, std::chrono::milliseconds(ms));
    }

private:
    std::thread m_thread;
    std::mutex m_event_mutex;
    std::condition_variable m_event_cond;

    RmFrameQueue* m_video_frame_queue = nullptr;
    RmClock* m_clock = nullptr;

    int64_t m_base_frame_duration{ RM_DEFAULT_VIDEO_FRAME_DURATION };
    std::atomic<int64_t> m_prev_frame_pts{ AV_NOPTS_VALUE };
    std::atomic<int64_t> m_prev_frame_duration{ 0 };
    std::atomic<int64_t> m_prev_frame_display_time{ 0 };
};

NAMESPACE_RIME_END