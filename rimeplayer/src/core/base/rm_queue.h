/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements queues for audio/video packets, frames, 
  and PCM data.
 *******************************************************************/

#pragma once
#include <vector>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <memory>
#include <algorithm>
#include "rm_foundation.h"
#include "rm_defs.h"
#include "rm_types.h"
#include "rm_object_pool.h"

NAMESPACE_RIME_BEGIN

// RmPacketQueue
class RmPacketQueue {
public:
    void init(size_t max_size, std::shared_ptr<RmAVPacketPool> pool,
        std::mutex* mutex, std::condition_variable* cv_push) {
        m_max_size = max_size; 
        m_mutex = mutex;
        m_cv_push = cv_push;
        m_packet_pool = pool;
        RM_ASSERT(m_mutex != nullptr && m_cv_push != nullptr && m_packet_pool != nullptr);
    }

    ~RmPacketQueue() {
        stop();
        clear();
    }

    void start(bool cleanup = true) {
        std::lock_guard<std::mutex> lock(*m_mutex);
        m_running = true;

        if (cleanup) {
            while (!m_queue.empty()) {
                AVPacket* pkt = m_queue.front();
                release(pkt);
                m_queue.pop_front();
            }

            (*m_cv_push).notify_all();
        }
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(*m_mutex);
            m_running = false;
        }
        m_cv_pop.notify_all();
        (*m_cv_push).notify_all();
    }

    void wait_for_push(int timeout_ms) {
        std::unique_lock<std::mutex> lock(*m_mutex);
        (*m_cv_push).wait_for(lock, std::chrono::milliseconds(timeout_ms));
    }

    void wakeup_push_wait() {
        (*m_cv_push).notify_all();
    }

    void wakeup_pop_wait() {
        m_cv_pop.notify_all();
    }

    bool peek(AVPacket** pkt) {
        std::lock_guard<std::mutex> lock(*m_mutex);
        if (m_queue.empty() || !m_running) {
            return false;
        } else {
            *pkt = m_queue.front();
            return true;
        }
    }

    void push(AVPacket* pkt) {
        if (pkt == nullptr) {
            return;
        }

        std::unique_lock<std::mutex> lock(*m_mutex);
        if (!m_running) {
            release(pkt);
            return;
        }

        m_queue.push_back(pkt);
        m_cv_pop.notify_one();
    }

    AVPacket* pop(int timeout_ms = 50) {
        std::unique_lock<std::mutex> lock(*m_mutex);
        m_cv_pop.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this]() {
            return !m_queue.empty() || !m_running; });

        if (!m_running || m_queue.empty()) {
            return nullptr;
        }

        AVPacket* pkt = m_queue.front();
        m_queue.pop_front();
        (*m_cv_push).notify_one();

        return pkt;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        while (!m_queue.empty()) {
            AVPacket* pkt = m_queue.front();
            release(pkt);
            m_queue.pop_front();
        }

        (*m_cv_push).notify_all();
    }

    bool empty() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        return m_queue.size() == 0;
    }

    bool full() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        return m_queue.size() >= m_max_size;
    }

    size_t size() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        return m_queue.size();
    }

    size_t max_size() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        return m_max_size;
    }

    void set_max_size(size_t size) {
        std::lock_guard<std::mutex> lock(*m_mutex);
        m_max_size = size;
    }

    size_t byte_size() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        size_t sz = 0;
        for (const auto& pkt : m_queue) {
            sz += (pkt->size + sizeof(AVPacket));
        }

        return sz;
    }

    int64_t duration() {
        std::lock_guard<std::mutex> lock(*m_mutex);
        int64_t time = 0;
        for (const auto& pkt : m_queue) {
            time += av_rescale_q(pkt->duration, pkt->time_base, RM_TIME_BASE_Q_US);
        }

        return time;
    }

    AVPacket* acquire() {
        return m_packet_pool->acquire();
    }

    void release(AVPacket*& pkt) {
        m_packet_pool->release(pkt);
    }

    RmAVPacketPool* pool() {
        return m_packet_pool.get();
    }

private:
    bool m_running{ true };
    size_t m_max_size;
    std::deque<AVPacket*> m_queue;
    std::shared_ptr<RmAVPacketPool> m_packet_pool;

    std::mutex* m_mutex = nullptr;
    std::condition_variable m_cv_pop;
    std::condition_variable* m_cv_push = nullptr;
};

// RmFrameQueue
class RmFrameQueue {
public:
    void init(size_t max_size, std::shared_ptr<RmAVFramePool> pool) {
        m_max_size = max_size;
        m_frame_pool = pool;
    }

    ~RmFrameQueue() { 
        stop();
        clear(); 
    }

    void start(bool cleanup = true) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_running = true;

        if (cleanup) {
            while (!m_queue.empty()) {
                AVFrame* frame = m_queue.front();
                release(frame);
                m_queue.pop_front();
            }

            m_cv_push.notify_all();
        }
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_running = false;
        }
        m_cv_pop.notify_all();
        m_cv_push.notify_all();
    }

    void wait_for_push(int timeout_ms) {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv_push.wait_for(lock, std::chrono::milliseconds(timeout_ms));
    }

    void wakeup_push_wait() {
        m_cv_push.notify_all();
    }

    void wakeup_pop_wait() {
        m_cv_pop.notify_all();
    }

    void push(AVFrame* frame) {
        if (frame == nullptr) {
            return;
        }

        std::unique_lock<std::mutex> lock(m_mutex);
        if (!m_running) {
            if (frame) {
                release(frame);
            }
            return;
        }

        m_queue.push_back(frame);
        m_cv_pop.notify_one();
    }

    bool pop(AVFrame*& frame, int timeout_ms = 0) {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (timeout_ms > 0) {
            m_cv_pop.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this]() { 
                return !m_queue.empty() || !m_running; });
        }
        if (!m_running || m_queue.empty()) {
            return false;
        }

        frame = m_queue.front();
        m_queue.pop_front();
        m_cv_push.notify_one();

        return true;
    }

    void peek(bool& has_frame, bool has_next_frame, RmFrame& frame, RmFrame& next_frame) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_queue.empty() || !m_running) {
            has_frame = false;
            has_next_frame = false;
            return;
        }

        AVFrame* vframe = m_queue[0];
        has_frame = true;
        frame.pts = vframe->pts;
        frame.duration = vframe->duration;
        frame.userdata = vframe;

        if (m_queue.size() > 1) {
            AVFrame* next_vframe = m_queue[1];
            has_next_frame = true;
            next_frame.pts = next_vframe->pts;
            next_frame.duration = next_vframe->duration;
            next_frame.userdata = next_vframe;
        } else {
            has_next_frame = false;
        }
    }

    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        while (!m_queue.empty()) {
            AVFrame* frame = m_queue.front();
            release(frame);
            m_queue.pop_front();
        }

        m_cv_push.notify_all();
    }

    size_t size() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size();
    }

    size_t max_size() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_max_size;
    }

    void set_max_size(size_t size) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_max_size = size;
    }

    bool empty() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size() == 0;
    }

    bool full() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size() >= m_max_size;
    }

    AVFrame* acquire() {
        return m_frame_pool->acquire();
    }

    void release(AVFrame*& frame) {
        m_frame_pool->release(frame);
    }

    RmAVFramePool* pool() {
        return m_frame_pool.get();
    }

private:
    bool m_running{ true };
    size_t m_max_size;
    std::deque<AVFrame*> m_queue;
    std::shared_ptr<RmAVFramePool> m_frame_pool;

    std::mutex m_mutex;
    std::condition_variable m_cv_pop;
    std::condition_variable m_cv_push;
};

// RmAudioBuffer
class RmAudioBuffer {
    struct AudioChunk {
        size_t size = 0;
        int64_t duration = 0;
        int64_t pts = 0;

        AudioChunk() = default;
        AudioChunk(size_t s, int64_t d, int64_t p)
            : size(s), duration(d), pts(p) {
        }
    };

public:
    RmAudioBuffer(size_t capacity = 1024 * 1024)
        : m_capacity(capacity), m_real_capacity(m_capacity * 2) {
        m_buffer.resize(m_real_capacity);
        m_buffer_index = 0;
    }

    ~RmAudioBuffer() {
        stop();
    }

    void start(bool cleanup = true) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_running = true;

        if (cleanup) {
            m_buffer_index = 0;
            m_chunks.clear();
            m_cv_write.notify_one();
        }
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_running = false;
        }
        m_cv_write.notify_all();
        m_cv_read.notify_all();
    }

    void wait_for_write(int timeout_ms) {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv_write.wait_for(lock, std::chrono::milliseconds(timeout_ms));
    }

    void wakeup_write_wait() {
        m_cv_write.notify_all();
    }

    bool enable_read_wait(bool enable) {
        std::lock_guard<std::mutex> lock(m_mutex);
        bool old_val = m_enable_read_wait;
        m_enable_read_wait = enable;

        if (!enable) {
            m_cv_read.notify_all();
        }

        return old_val;
    }

    bool write(const uint8_t* data, size_t size, int64_t duration, int64_t pts) {
        if (data == nullptr || duration <= 0 || size == 0) {
            return true;
        }

        std::unique_lock<std::mutex> lock(m_mutex);
        if (!m_running) {
            return false;
        }
        if (m_buffer_index + size >= m_real_capacity) {
            // Under normal circumstances, this should not happen, however, 
            // if a failure does occur, it will result in discontinuous audio data.
            RM_LOGERROR("[ABuffer] Failed to write data, the data size exceeds the maximum limit\n");
            return false;
        }

        // Write the data to the position: start + m_buffer_index
        std::memcpy(m_buffer.data() + m_buffer_index, data, size);
        m_buffer_index += size;
        m_chunks.emplace_back(size, duration, pts);

        // Notify the reading thread that data is available.
        m_cv_read.notify_one();

        return true;
    }

    bool read(uint8_t* out_data, size_t len, int64_t& target_pts, size_t& readed_size, size_t& remaining_size, int timeout_ms = 50) {
        if (len == 0 || out_data == nullptr) {
            readed_size = 0;
            remaining_size = 0;
            return false;
        }

        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv_read.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this, len] {
            return !m_running || !m_enable_read_wait || (m_buffer_index >= len);
        });

        if (!m_running || m_buffer_index == 0) {
            readed_size = 0;
            remaining_size = m_buffer_index;
            return false;
        }

        // Read data and obtain the starting PTS
        size_t bytes_to_read = (std::min)(len, m_buffer_index);
        target_pts = get_and_consume_pts(bytes_to_read);
        std::memcpy(out_data, m_buffer.data(), bytes_to_read);

        readed_size = bytes_to_read;
        remaining_size = m_buffer_index - bytes_to_read;

        // Move the remaining data to the beginning
        if (remaining_size > 0) {
            std::memmove(m_buffer.data(), m_buffer.data() + bytes_to_read, remaining_size);
        }
        m_buffer_index = remaining_size;

        // Notify the write thread that it can write data.
        m_cv_write.notify_one();
        return true;
    }

    void clear() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_buffer_index = 0;
            m_chunks.clear();
        }
        m_cv_write.notify_one();
    }

    size_t size() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_buffer_index;
    }

    size_t capacity() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_capacity;
    }

    size_t real_capacity() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_real_capacity;
    }

    void set_capacity(size_t size) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_buffer_index = 0;
        m_chunks.clear();

        m_capacity = size;
        m_real_capacity = m_capacity * 2;
        m_buffer.resize(m_real_capacity);
    }

    bool empty() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_buffer_index == 0;
    }

    bool full() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_buffer_index >= m_capacity;
    }

    int64_t duration() {
        std::lock_guard<std::mutex> lock(m_mutex);
        int64_t d = 0;
        for (auto& chunk : m_chunks) {
            d += chunk.duration;
        }

        return d;
    }

private:
    // Based on the number of bytes consumed (`len`), calculate and deduct the 
    // corresponding amount from the chunk queue, then return the correct starting PTS.
    int64_t get_and_consume_pts(size_t len) {
        if (m_chunks.empty()) {
            return AV_NOPTS_VALUE;
        }

        int64_t target_pts = m_chunks.front().pts;
        size_t bytes_to_consume = len;

        // Iterate through and consume the corresponding chunk metadata
        while (bytes_to_consume > 0 && !m_chunks.empty()) {
            auto& chunk = m_chunks.front();
            if (bytes_to_consume >= chunk.size) {
                // The chunk has been completely consumed.
                bytes_to_consume -= chunk.size;
                if (m_chunks.size() > 1) {
                    target_pts = m_chunks.at(1).pts;
                } else {
                    target_pts = chunk.pts + chunk.duration;
                }
                
                m_chunks.pop_front(); 
            } else {
                // The chunk has been partially consumed, update chunk info
                if (chunk.size > 0) {
                    double precent = double(bytes_to_consume) / chunk.size;
                    int64_t duration_consumed = int64_t(precent* chunk.duration);

                    chunk.size = chunk.size - bytes_to_consume;
                    chunk.duration = chunk.duration - duration_consumed;
                    chunk.pts = chunk.pts + duration_consumed;

                    target_pts = chunk.pts;
                }
                break;
            }
        }

        return target_pts;
    }

private:
    size_t m_capacity = 0;
    size_t m_real_capacity = 0;
    size_t m_buffer_index = 0;
    std::vector<uint8_t> m_buffer;
    std::deque<AudioChunk> m_chunks;

    bool m_running = true;
    bool m_enable_read_wait = true;
    std::mutex m_mutex;
    std::condition_variable m_cv_write;
    std::condition_variable m_cv_read;
};

// RmGopQueue
class RmGopQueue {
public:
    RmGopQueue(size_t size, AVRational time_base)
        : m_pool(size), m_time_base(time_base) {
        m_queue.reserve(size);
        m_max_size = std::max<size_t>(size * 2, 400);
    }

    ~RmGopQueue() {
        clear();
    }

    const std::vector<AVPacket*>& packets() const {
        return m_queue;
    }

    void push(AVPacket* pkt) {
        if (!pkt) {
            return;
        }

        if (pkt->flags & AV_PKT_FLAG_KEY) {
            clear();
        }

        if (m_queue.empty() && !(pkt->flags & AV_PKT_FLAG_KEY)) {
            return; // Skip non-key frames
        }

        AVPacket* copy = m_pool.acquire();
        if (av_packet_ref(copy, pkt) < 0) {
            m_pool.release(copy);
            return;
        }

        m_queue.push_back(copy);

        // Check whether it is an extremely long GOP; such cases can lead to 
        // excessive caching, so this GOP will no longer be backed up.
        if (m_queue.size() > m_max_size) {
            RM_LOGWARN("[GopQueue] Queue size exceeds the maximum limit %d\n", m_max_size);
            clear();
        }
    }

    void clear() {
        for (auto* pkt : m_queue) {
            m_pool.release(pkt);
        }
        m_queue.clear();
    }

    size_t size() const {
        return m_queue.size();
    }

    std::string queue_info() const {
        int key_count = 0;
        int64_t first_pts = 0;
        int64_t last_pts = 0;
        size_t byte_size = 0;
        bool first_is_key = false;
        bool last_is_key = false;

        for (int i = 0; i < m_queue.size(); i++) {
            AVPacket* pkt = m_queue[i];

            if (pkt->flags & AV_PKT_FLAG_KEY) {
                key_count++;
            }
            
            byte_size += (pkt->size + sizeof(AVPacket));

            if (i == 0) {
                first_is_key = pkt->flags & AV_PKT_FLAG_KEY;
                if (pkt->pts != AV_NOPTS_VALUE) {
                    AVRational time_base = is_timebase_valid(pkt->time_base) ? pkt->time_base : m_time_base;
                    if (is_timebase_valid(time_base)) {
                        first_pts = av_rescale_q(pkt->pts, time_base, RM_TIME_BASE_Q_US);
                    }
                }
            } else if (i == m_queue.size() - 1) {
                last_is_key = pkt->flags & AV_PKT_FLAG_KEY;
                if (pkt->pts != AV_NOPTS_VALUE) {
                    AVRational time_base = is_timebase_valid(pkt->time_base) ? pkt->time_base : m_time_base;
                    if (is_timebase_valid(time_base)) {
                        last_pts = av_rescale_q(pkt->pts, time_base, RM_TIME_BASE_Q_US);
                    }
                }
            }
        }

        std::string s = format_str("qsize = %d, byte_size = %uKB, key_count = %d, first_is_key = %d, last_is_key = %d, first_pts = %lld us, last_pts = %lld us\n",
            m_queue.size(), byte_size/1024, key_count, first_is_key, last_is_key, first_pts, last_pts);
        return s;
    }

private:
    static bool is_timebase_valid(AVRational time_base) {
        return time_base.num > 0 && time_base.den > 0;
    }

private:
    RmAVPacketPool m_pool;
    std::vector<AVPacket*> m_queue; // [key] .... [last]
    size_t m_max_size{ 512 };
    AVRational m_time_base{ 0, 1000 };
};

NAMESPACE_RIME_END
