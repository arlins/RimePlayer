/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  
  This file implements a wrapper around the player core and 
  provides an interface for external use. please NOTE that 
  RmPlayer must be used in main thread

  Building
    - Building static library:
         - No configuration required
    - Building dynamic library:
         - #define RM_DYNAMIC_LIB to build for a dynamic library.
        - "#define RM_EXPORT" to export APIs
 *******************************************************************/

#pragma once
#include "rm_core_public.h"
#include "rm_playback_observer.h"
#include "rm_playback_options.h"

#if RM_CXX < RM_CXX14
#error "RmPlayer require C++14 or later. Please compile with -std=c++14 or higher."
#endif

#ifdef RM_OS_ANDROID
#include <jni.h>
#endif

NAMESPACE_RIME_BEGIN

struct RmPlayerPrivate;
class RM_API RmPlayer {
    RM_DISABLE_COPY(RmPlayer);
    RM_DISABLE_MOVE(RmPlayer);

public:
    RmPlayer();
    virtual ~RmPlayer();

public:
    void addObserver(RmPlaybackObserver* obs);
    void removeObserver(RmPlaybackObserver* obs);

public:
    void open(const RmPlaybackOptions& opts) const;
    void close() const;
    void play() const;
    void pause() const;

    // Controls the overall pipeline state to prevent hardware decoding or
    // background execution issues on mobile platforms (e.g., iOS/Android).
    // Call suspend() before entering background, and resume() upon 
    // returning to foreground.
    void suspend() const;
    void resume() const;

    void seek(int64_t target_pos_us) const;
    void seekToOffset(int64_t offset_us) const;

    // 1000 = 1.0x
    void setSpeed(int32_t speed) const;
    int32_t getSpeed() const;

    // 0-100
    void setVolume(int32_t val) const;
    int32_t getVolume() const;

    int64_t getDuration() const;
    int64_t getCurrentPlaybackTime() const;
    int64_t getBufferedDuration() const;

    bool isOpened() const;
    bool isPlaying() const;
    bool isSuspended() const;
    bool isSeeking() const;
    bool isBuffering() const;
    bool isPlaybackFinished() const;

    bool hasVideo() const;
    bool hasAudio() const;
    int32_t getVideoWidth() const;
    int32_t getVideoHeight() const;

    int64_t getSyncClock() const;
    size_t getDebugRuntimeInfo(char* output_buffer, size_t max_len) const;
    RmDecodeType getDecodeType() const;
    RmFrameType getFrameType() const;

#ifdef RM_OS_ANDROID
    void rebuildVideoDecoder(jobject surface);
#else
    void rebuildVideoDecoder();
#endif

private:
    RmPlayerPrivate* d;
};

// APIs
inline RM_API bool transferHwFrameToCpu(const RmVideoFrame& hw_frame, RmVideoFrame& out_cpu_frame);

NAMESPACE_RIME_END


// =================================
// Implements
// Move implements to .cpp if you need to build RmPlayer
// as a dynamic-link library.
// =================================

#include <atomic>
#include <utility>
#include <vector>
#include <memory>
#include <string>
#include <cstdint>
#include <mutex>
#include "../core/rm_engine.h"

NAMESPACE_RIME_BEGIN

#define RM_CHECK_MAIN_THREAD() RM_ASSERT(OperationMainQueue::isMainThread())

struct RmPlayerSharedData {
    std::shared_ptr<RmPlaybackEngine> engine;
    std::atomic<bool> is_alive{ true };
    std::vector<RmPlaybackObserver*> observers;

    std::mutex frame_mutex;
    RmVideoFrame last_video_frame;

    void releaseLastVideoFrame() {
        RmVideoFrame video_frame;
        {
            std::lock_guard<std::mutex> lock(frame_mutex);
            video_frame = std::move(last_video_frame);
        }
        video_frame.release();
    }
};

struct RmPlayerPrivate {
    std::shared_ptr<RmPlayerSharedData> shared;
};

inline RmOpenOptions toOpenOptions(const RmPlaybackOptions& opts) {
    if (opts.d) {
        return opts.d->opts;
    }
    return RmOpenOptions{};
}

inline RmPlayer::RmPlayer() : d(new RmPlayerPrivate) {
    // Init main queue on main thread
    static std::once_flag once_flag_;
    std::call_once(once_flag_, [] {
        OperationMainQueue::startup();
    });

    RM_CHECK_MAIN_THREAD();
    d->shared = make_shared_ptr<RmPlayerSharedData>();
    d->shared->engine = RmPlaybackEngine::createShared();
    d->shared->is_alive = true;

    auto shared = d->shared;

    // All callbacks from engine are called in engine internal threads
    // Please NOTE that we hold a strong `shared_ptr` within a closure 
    // is done for efficiency, as it avoids the need to call `lock()` every 
    // time when a callback is triggered. It is safe and will not result in 
    // memory leaks.
    d->shared->engine->setOnStreamOpened([shared, self = this](RmOpenError error, int code) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, error, code] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onStreamOpened(self, error, code);
                }
            }
        });
    });

    d->shared->engine->setOnStreamClosed([shared, self = this](RmCloseError error) {
        if (!shared->is_alive) {
            return;
        }

        shared->releaseLastVideoFrame();

        QueueOnMainThread([shared, self, reason = error.reason, error_code = error.error_code] {
             if (shared && shared->is_alive) {
                 auto observers = shared->observers;
                 for (auto& it : observers) {
                    it->onStreamClosed(self, reason, error_code);
                }
            }
        });
    });

    d->shared->engine->setOnPlayStateChanged([shared, self = this](bool paused) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, paused] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onPlayStateChanged(self, paused);
                }
            }
        });
    });

    d->shared->engine->setOnBufferingStarted([shared, self = this]() {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onBufferingStarted(self);
                }
            }
        });
    });

    d->shared->engine->setOnBufferingFinished([shared, self = this](bool success) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, success] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onBufferingFinished(self, success);
                }
            }
        });
    });

    d->shared->engine->setOnBufferingProgress([shared, self = this](int percent) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, percent] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onBufferingProgress(self, percent);
                }
            }
        });
    });

    d->shared->engine->setOnSeekStarted([shared, self = this](int64_t pos) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, pos] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onSeekStarted(self, pos);
                }
            }
        });
    });

    d->shared->engine->setOnSeekFinished([shared, self = this](int64_t pos, bool success) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, pos, success] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onSeekFinished(self, pos, success);
                }
            }
        });
    });

    d->shared->engine->setOnPositionChanged([shared, self = this](int64_t pos, int64_t duration) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, pos, duration] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onPositionChanged(self, pos, duration);
                }
            }
        });
    });

    d->shared->engine->setOnPlaybackFinished([shared, self = this] () {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onPlaybackFinished(self);
                }
            }
        });
    });

    d->shared->engine->setOnPlaybackWarning([shared, self = this](RmWarningType w) {
        if (!shared->is_alive) {
            return;
        }
        QueueOnMainThread([shared, self, w] {
            if (shared && shared->is_alive) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onPlaybackWarning(self, w);
                }
            }
        });
    });

    d->shared->engine->setOnVideoRenderedFrame([shared, self = this](RmVideoFrame frame) {
        if (!shared->is_alive.load()) {
            frame.release();
            return;
        }

        // Release old frame and move new frame to last_video_frame
        RmVideoFrame old_frame;
        {
            std::lock_guard<std::mutex> lock(shared->frame_mutex);
            old_frame = std::move(shared->last_video_frame);
            shared->last_video_frame = std::move(frame);
        }
        old_frame.release();

        // Post frame to UI
        QueueOnMainThread([shared, self] {
            if (!shared || !shared->is_alive.load()) {
                return;
            }

            RmVideoFrame video_frame;
            {
                std::lock_guard<std::mutex> lock(shared->frame_mutex);
                video_frame = std::move(shared->last_video_frame);
            }

            if (!video_frame.empty()) {
                auto observers = shared->observers;
                for (auto& it : observers) {
                    it->onVideoRenderedFrame(self, video_frame);
                }
                video_frame.release();
            }
        });
    });

    // Init
    d->shared->engine->init();
}

inline RmPlayer::~RmPlayer() {
    RM_CHECK_MAIN_THREAD();
    d->shared->is_alive.store(false);
    d->shared->engine->close();
    d->shared->engine->quit();
    d->shared->releaseLastVideoFrame();

    delete d;
    d = nullptr;
}

inline void RmPlayer::addObserver(RmPlaybackObserver* obs) {
    RM_CHECK_MAIN_THREAD();
    for (auto& it : d->shared->observers) {
        if (it == obs) {
            return;
        }
    }
    d->shared->observers.push_back(obs);
}

inline void RmPlayer::removeObserver(RmPlaybackObserver* obs) {
    RM_CHECK_MAIN_THREAD();
    for (auto it = d->shared->observers.begin(); it != d->shared->observers.end(); it++) {
        if (*it == obs) {
            d->shared->observers.erase(it);
            break;
        }
    }
}

inline void RmPlayer::open(const RmPlaybackOptions& opts) const {
    d->shared->engine->open(toOpenOptions(opts));
}

inline void RmPlayer::close() const {
    d->shared->engine->close();
}

inline void RmPlayer::play() const {
    d->shared->engine->play();
}

inline void RmPlayer::pause() const {
    d->shared->engine->pause();
}

inline void RmPlayer::suspend() const {
    d->shared->engine->suspend();
}

inline void RmPlayer::resume() const {
    d->shared->engine->resume();
}

inline void RmPlayer::seek(int64_t target_pos_us) const {
    d->shared->engine->seek(target_pos_us);
}

inline void RmPlayer::seekToOffset(int64_t offset_us) const {
    d->shared->engine->seekToOffset(offset_us);
}

inline void RmPlayer::setSpeed(int32_t speed) const {
    d->shared->engine->setSpeed(speed);
}

inline void RmPlayer::setVolume(int32_t val) const {
    d->shared->engine->setVolume(val);
}

inline int64_t RmPlayer::getDuration() const {
    return d->shared->engine->getDuration();
}

inline int64_t RmPlayer::getCurrentPlaybackTime() const {
    return d->shared->engine->getCurrentPlaybackTime();
}

inline int64_t RmPlayer::getBufferedDuration() const {
    return d->shared->engine->getBufferedDuration();
}

inline int32_t RmPlayer::getSpeed() const {
    return d->shared->engine->getSpeed();
}

inline int32_t RmPlayer::getVolume() const {
    return d->shared->engine->getVolume();
}

inline int64_t RmPlayer::getSyncClock() const {
    return d->shared->engine->getSyncClock();
}

inline size_t RmPlayer::getDebugRuntimeInfo(char* output_buffer, size_t max_len) const {
    return d->shared->engine->getDebugRuntimeInfo(output_buffer, max_len);
}

inline RmDecodeType RmPlayer::getDecodeType() const {
    return d->shared->engine->getOpenOptions().decoder_type;
}

inline RmFrameType RmPlayer::getFrameType() const {
    return d->shared->engine->getOpenOptions().frame_type;
}

inline bool RmPlayer::isOpened() const {
    return d->shared->engine->isOpened();
}

inline bool RmPlayer::isPlaying() const {
    return d->shared->engine->isPlaying();
}

inline bool RmPlayer::isSuspended() const {
    return d->shared->engine->isSuspended();
}

inline bool RmPlayer::isSeeking() const {
    return d->shared->engine->isSeeking();
}

inline bool RmPlayer::isBuffering() const {
    return d->shared->engine->isBuffering();
}

inline bool RmPlayer::isPlaybackFinished() const {
    return d->shared->engine->isPlaybackFinished();
}

inline bool RmPlayer::hasVideo() const {
    return d->shared->engine->getStreamInfo().hasVideo();
}

inline bool RmPlayer::hasAudio() const {
    return d->shared->engine->getStreamInfo().hasAudio();
}

inline int32_t RmPlayer::getVideoWidth() const {
    return d->shared->engine->getStreamInfo().video.width;
}

inline int32_t RmPlayer::getVideoHeight() const {
    return d->shared->engine->getStreamInfo().video.height;
}

#ifdef RM_OS_ANDROID
inline void RmPlayer::rebuildVideoDecoder(jobject surface) {
    if (d->shared->engine->getOpenOptions().decoder_type == RM_DECODE_TYPE_HARDWARE) {
        d->shared->releaseLastVideoFrame();
    }
    d->shared->engine->rebuildVideoDecoder(surface);
}
#else
inline void RmPlayer::rebuildVideoDecoder() {
    if (d->shared->engine->getOpenOptions().decoder_type == RM_DECODE_TYPE_HARDWARE) {
        d->shared->releaseLastVideoFrame();
    }
    d->shared->engine->rebuildVideoDecoder();
}
#endif

// ========================================
// APIs
// ========================================

inline bool transferHwFrameToCpu(const RmVideoFrame& hw_frame, RmVideoFrame& out_cpu_frame) {
    return transferHwFrameToCpuFrame(hw_frame, out_cpu_frame);
}

NAMESPACE_RIME_END
