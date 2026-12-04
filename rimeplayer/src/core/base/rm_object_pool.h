/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements object pools for AVPacket/AVFrame.
 *******************************************************************/

#pragma once
#include <vector>
#include <mutex>
#include "rm_foundation.h"
#include "rm_ffmpeg_include.h"

NAMESPACE_RIME_BEGIN

using RmPoolMutex = FastMutex;

// RmAVPacketPool
class RmAVPacketPool {
    static constexpr size_t kAVPacketSize = sizeof(AVPacket);

public:
    explicit RmAVPacketPool(size_t capacity = 200) : m_capacity(capacity) {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        m_pool.reserve(capacity);
        for (size_t i = 0; i < capacity; ++i) {
            AVPacket* pkt = av_packet_alloc();
            if (pkt) {
                m_pool.push_back(pkt);
            }
        }
    }

    ~RmAVPacketPool() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        for (AVPacket* pkt : m_pool) {
            av_packet_free(&pkt);
        }
        m_pool.clear();
    }

    AVPacket* acquire() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        if (!m_pool.empty()) {
            AVPacket* pkt = m_pool.back();
            m_pool.pop_back();
            return pkt;
        }

        return av_packet_alloc();
    }

    void release(AVPacket*& pkt) {
        if (!pkt) {
            return;
        }

        av_packet_unref(pkt);

        std::lock_guard<RmPoolMutex> lock(m_mutex);
        if (m_pool.size() < m_capacity) {
            m_pool.push_back(pkt);
        } else {
            av_packet_free(&pkt);
        }

        pkt = nullptr;
    }

    size_t available_size() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        return m_pool.size();
    }

    size_t capacity() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        return m_capacity;
    }

private:
    RmPoolMutex m_mutex;
    std::vector<AVPacket*> m_pool;
    size_t m_capacity;
};

// RmAVFramePool
class RmAVFramePool {
    static constexpr size_t kAVFrameSize = sizeof(AVFrame);

public:
    explicit RmAVFramePool(size_t capacity = 30) : m_capacity(capacity) {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        m_pool.reserve(capacity);
        for (size_t i = 0; i < capacity; ++i) {
            AVFrame* frame = av_frame_alloc();
            if (frame) {
                m_pool.push_back(frame);
            }
        }
    }

    ~RmAVFramePool() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        for (AVFrame* frame : m_pool) {
            av_frame_free(&frame);
        }
        m_pool.clear();
    }

    AVFrame* acquire() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        if (!m_pool.empty()) {
            AVFrame* frame = m_pool.back();
            m_pool.pop_back();
            return frame;
        }

        return av_frame_alloc();
    }

    void release(AVFrame*& frame) {
        if (!frame) {
            return;
        }

        av_frame_unref(frame);

        std::lock_guard<RmPoolMutex> lock(m_mutex);
        if (m_pool.size() < m_capacity) {
            m_pool.push_back(frame);
        } else {
            av_frame_free(&frame);
        }

        frame = nullptr;
    }

    size_t available_size() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        return m_pool.size();
    }

    size_t capacity() {
        std::lock_guard<RmPoolMutex> lock(m_mutex);
        return m_capacity;
    }

private:
    RmPoolMutex m_mutex;
    std::vector<AVFrame*> m_pool;
    size_t m_capacity;
};

NAMESPACE_RIME_END