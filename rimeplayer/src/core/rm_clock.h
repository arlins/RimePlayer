/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements audio/video sync clock
 *******************************************************************/

#pragma once
#include <atomic>
#include <chrono>
#include "base/rm_types.h"
#include "base/rm_utils_av.h"


NAMESPACE_RIME_BEGIN

// RmClock
class RmClock {
public:
    enum SyncClockType {
        SYNC_AUDIO_MASTER,
        SYNC_VIDEO_MASTER
    };

    void setSyncClockType(SyncClockType type) {
        m_type = type;
    }

    bool isSyncAudioMaster() const {
        return m_type == SYNC_AUDIO_MASTER;
    }

    bool isSyncVideoMaster() const {
        return m_type == SYNC_VIDEO_MASTER;
    }

    void reset() {
        m_pts.store(0, std::memory_order_relaxed);
    }

    int64_t getSyncClock() const {
        return m_pts.load(std::memory_order_relaxed);
    }

    void setSyncClock(int64_t pts) {
        int64_t old_pts = m_pts.load(std::memory_order_relaxed);
        if (pts < old_pts) {
            RM_LOGINFO("[Clock] Sync clock moves back from %lld us to %lld us, offset = %lld us\n", 
                old_pts, pts, pts - old_pts);
        }
        m_pts.store(pts, std::memory_order_relaxed);
    }

    void pause(bool paused) {
        // Nothing to do 
    }

    void setSpeed(int32_t speed) {
        m_speed.store(speed, std::memory_order_relaxed);
    }

    int32_t getSpeed() const {
        return m_speed.load(std::memory_order_relaxed);
    }

private:
    std::atomic<SyncClockType> m_type{ SYNC_AUDIO_MASTER };
    std::atomic<int64_t> m_pts{ 0 };
    std::atomic<int32_t> m_speed{ 1000 };
};

NAMESPACE_RIME_END