/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements buffer checks.
 *******************************************************************/

#pragma once
#include <atomic>
#include "base/rm_types.h"

NAMESPACE_RIME_BEGIN

struct RmBufferingChecker {
    std::atomic<bool> m_buffering{ false };
    std::atomic<int64_t> m_start_time{ 0 };
    std::atomic<int> m_last_notified_percent{ -1 };

    RmPlaybackEventHandler* m_event_handler;

public:
    void init(RmPlaybackEventHandler* handler) {
        m_event_handler = handler;
    }

    void reset() {
        m_buffering = false;
        m_start_time = 0;
        m_last_notified_percent = -1;
    }

    void cancel() {
        RM_LOGINFO("[Buffering] Cancel buffering\n");
        reset();
    }

    bool isBuffering() {
        return m_buffering;
    }

    void check(int64_t playable_duration, int64_t buffered_duration, 
        bool paused, bool is_eof, bool pipeline_empty) {
        if (!m_event_handler
            || !m_event_handler->buffering_finished_cb
            || !m_event_handler->buffering_started_cb
            || !m_event_handler->buffering_progress_cb
            || playable_duration <= 0
            || buffered_duration < 0) {
            reset();
            return;
        }

        if (m_buffering) {
            if (is_eof) {
                RM_LOGINFO("[Buffering] Cancel buffering: eof reached, playable_duration = %lld ms\n", 
                    us2ms(playable_duration));

                notifyBufferingProcess(100);
                m_event_handler->buffering_finished_cb(true);
                reset();
                return; // EOF
            }
            if (paused) {
                cancel();
                return; // Paused
            }

            // Notify buffering process
            int percent = static_cast<int>((static_cast<double>(buffered_duration) / playable_duration) * 100.0);
            percent = (std::min)(100, (std::max)(0, percent));
            notifyBufferingProcess(percent);

            // Check If buffers are enough
            if (buffered_duration >= playable_duration) {
                RM_LOGINFO("[Buffering] Stop buffering, playable_duration = %lld ms, cost = %lld ms\n", 
                    us2ms(playable_duration), us2ms(now_time_us() - m_start_time));

                notifyBufferingProcess(100);
                m_event_handler->buffering_finished_cb(true);
                reset();
            }
        } else {
            if (!is_eof && !paused && pipeline_empty && buffered_duration < playable_duration) {
                RM_LOGINFO("[Buffering] Start buffering, playable_duration = %lld ms\n", us2ms(playable_duration));
                m_buffering = true;
                m_last_notified_percent = -1;
                m_start_time = now_time_us();
                m_event_handler->buffering_started_cb();
            }
        }
    }

private:
    void notifyBufferingProcess(int percent) {
        if (m_event_handler->buffering_progress_cb
            && percent != m_last_notified_percent) {
            m_last_notified_percent = percent;
            m_event_handler->buffering_progress_cb(percent);
        }
    }
};

NAMESPACE_RIME_END