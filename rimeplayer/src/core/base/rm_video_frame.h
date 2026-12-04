/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements video frame for rendering wraps av_frame.
 *******************************************************************/

#pragma once
#include <atomic>
#include <utility>
#include "rm_foundation.h"
#include "rm_ffmpeg_include.h"

 // =====================================
 // Public types
 // =====================================

NAMESPACE_RIME_BEGIN

using RmVideoFrameDeleter = void (*)(AVFrame*& frame);

namespace details {

struct RmVideoFrameControlBlock {
    std::atomic<int> ref_count{ 1 };
    AVFrame* frame = nullptr;
    RmVideoFrameDeleter deleter = nullptr;

    RmVideoFrameControlBlock(AVFrame* f, RmVideoFrameDeleter d)
        : frame(f), deleter(d) {
    }

    void addRef() noexcept {
        ref_count.fetch_add(1, std::memory_order_relaxed);
    }

    void release() noexcept {
        if (ref_count.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            if (frame && deleter) {
                deleter(frame);
                frame = nullptr;
            }
            delete this;
        }
    }
};

} // namespace details

// RmVideoFrame
class RM_API RmVideoFrame {
    details::RmVideoFrameControlBlock* m_ctrl = nullptr;

public:
    RmVideoFrame() = default;
    RmVideoFrame(AVFrame* frame, RmVideoFrameDeleter deleter) {
        if (frame) {
            m_ctrl = new details::RmVideoFrameControlBlock(frame, deleter);
        }
    }

    RmVideoFrame(const RmVideoFrame& other) noexcept : m_ctrl(other.m_ctrl) {
        if (m_ctrl) {
            m_ctrl->addRef();
        }
    }

    RmVideoFrame& operator=(const RmVideoFrame& other) noexcept {
        if (this != &other) {
            details::RmVideoFrameControlBlock* old = m_ctrl;
            m_ctrl = other.m_ctrl;
            if (m_ctrl) {
                m_ctrl->addRef();
            }
            if (old) {
                old->release();
            }
        }
        return *this;
    }

    RmVideoFrame(RmVideoFrame&& other) noexcept : m_ctrl(other.m_ctrl) {
        other.m_ctrl = nullptr;
    }

    RmVideoFrame& operator=(RmVideoFrame&& other) noexcept {
        if (this != &other) {
            release();
            m_ctrl = other.m_ctrl;
            other.m_ctrl = nullptr;
        }
        return *this;
    }

    ~RmVideoFrame() {
        release();
    }

    void release() noexcept {
        if (m_ctrl) {
            details::RmVideoFrameControlBlock* ctrl = m_ctrl;
            m_ctrl = nullptr;
            ctrl->release();
        }
    }

    bool empty() const noexcept {
        return m_ctrl == nullptr || m_ctrl->frame == nullptr;
    }

    AVFrame* avframe() const noexcept {
        return m_ctrl ? m_ctrl->frame : nullptr;
    }

public:
    int64_t pts() const {
        if (avframe() == nullptr) {
            return 0;
        }
        return avframe()->pts;
    }

    int64_t duration() const {
        if (avframe() == nullptr) {
            return 0;
        }
        return avframe()->duration;
    }

    int width() const {
        if (avframe() == nullptr) {
            return 0;
        }
        return avframe()->width;
    }

    int height() const {
        if (avframe() == nullptr) {
            return 0;
        }
        return avframe()->height;
    }

    void* buffer() const {
        if (avframe() == nullptr) {
            return nullptr;
        }
        return avframe()->data[0];
    }

    int linesize(int idx) const {
        if (avframe() == nullptr || idx >= AV_NUM_DATA_POINTERS) {
            return 0;
        }
        return avframe()->linesize[idx];
    }

    AVPixelFormat format() const {
        if (avframe() == nullptr) {
            return AV_PIX_FMT_NONE;
        }
        return (AVPixelFormat)(avframe()->format);
    }

    int colorspace() const {
        if (avframe() == nullptr) {
            return AVCOL_SPC_UNSPECIFIED;
        }
        return avframe()->colorspace;
    }

    int color_range() const {
        if (avframe() == nullptr) {
            return AVCOL_RANGE_UNSPECIFIED;
        }
        return avframe()->color_range;
    }

    bool is_hw_frame() const {
        AVFrame* frame = avframe();
        if (frame == nullptr) {
            return false;
        }
        if (frame->hw_frames_ctx != nullptr) {
            return true;
        }

        const AVPixFmtDescriptor* desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(frame->format));
        if (desc && (desc->flags & AV_PIX_FMT_FLAG_HWACCEL) != 0) {
            return true;
        }

        return false;
    }

    bool is_cpu_memory_frame() const {
        AVFrame* frame = avframe();
        if (frame == nullptr) {
            return false;
        }
        if (frame->hw_frames_ctx != nullptr || frame->data[0] == nullptr) {
            return false;
        }

        const AVPixFmtDescriptor* desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(frame->format));
        if (!desc) {
            return false;
        }

        return (desc->flags & AV_PIX_FMT_FLAG_HWACCEL) == 0;
    }

    bool is_pix_format_rgba32() const {
        if (avframe() == nullptr) {
            return false;
        }
        return avframe()->format == AV_PIX_FMT_RGBA;
    }

    bool is_pix_format_bgra32() const {
        if (avframe() == nullptr) {
            return false;
        }
        return avframe()->format == AV_PIX_FMT_BGRA;
    }

#ifdef RM_OS_WIN // Windows
    bool is_hw_d3d_frame() const {
        if (avframe() == nullptr) {
            return false;
        }
        return avframe()->format == AV_PIX_FMT_D3D11;
    }

    ID3D11Texture2D* hw_d3d_texture() const {
        if (avframe() == nullptr) {
            return nullptr;
        }
        return (ID3D11Texture2D*)(avframe()->data[0]);
    }

    int hw_texture_slice_index() const {
        if (avframe() == nullptr) {
            return 0;
        }
        return (int)(intptr_t)(avframe()->data[1]);
    }
#endif

#ifdef RM_OS_DARWIN // Apple
    bool is_hw_darwin_frame() const {
        if (avframe() == nullptr) {
            return false;
        }
        return avframe()->format == AV_PIX_FMT_VIDEOTOOLBOX;
    }

    CVPixelBufferRef darwin_pixel_buffer() const {
        if (avframe() == nullptr) {
            return nullptr;
        }
        return (CVPixelBufferRef)(avframe()->data[3]);
    }
#endif

#ifdef RM_OS_ANDROID // Android
    bool is_hw_mediacodec_frame() const {
        if (avframe() == nullptr) {
            return false;
        }
        return avframe()->format == AV_PIX_FMT_MEDIACODEC;
    }

    AVMediaCodecBuffer* hw_mediacodec_buffer() const {
        if (!is_hw_mediacodec_frame()) {
            return nullptr;
        }
        return reinterpret_cast<AVMediaCodecBuffer*>(avframe()->data[3]);
    }
#endif
};

NAMESPACE_RIME_END
