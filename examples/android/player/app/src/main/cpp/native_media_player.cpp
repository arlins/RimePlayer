// android_media_player.cpp
#include <vector>
#include <functional>
#include <thread>
#include "native_media_player.h"
#include <android/log.h>
#include <android/native_window_jni.h>
#include "android_utils.h"
#include "media_defs.h"
#include "coperation_queue.h"

namespace {

    void postMainTask(std::function<void()> task) {
        if (task) {
            cop::PerformOnMainThread(std::move(task));
        }
    }

} // namespace

NativeMediaPlayer::NativeMediaPlayer(JavaVM* jvm, JNIEnv* jni_env, jobject player_obj) {
    m_player = make_unique_ptr<RmPlayer>();
    m_player->addObserver(this);
    m_bridge = make_unique_ptr<MediaPlaybackBridge>(jvm, jni_env, player_obj);

    static std::once_flag once_flag;
    std::call_once(once_flag, [] {
        cop::OperationMainQueue::startup();
    });

    if (jvm != nullptr) {
        static std::once_flag once_flag;
        std::call_once(once_flag, [jvm] {
            RmPlaybackOptions::setAndroidJavaVm(jvm);
        });
    }
}

NativeMediaPlayer::~NativeMediaPlayer() {

    close();
    if (m_player) {
        m_player->removeObserver(this);
        m_player.reset();
    }
    {
        std::lock_guard<std::mutex> lock(m_windowMutex);
        releaseSurfaceNoLock();
    }
    m_bridge.reset();
}

void NativeMediaPlayer::open(const std::string& url, bool autoPlay, bool hardwareRendering, int64_t seek_pos) {
    if (!m_player || url.empty()) {
        LOG_ERROR("Failed to open, open params is invalid");
        if (m_bridge) {
            m_bridge->onStreamOpened(false, MP_NATIVE_OPEN_ERROR_INPUT_PARAMS_INVALID);
        }
        return;
    }
    if (hardwareRendering && m_surface == nullptr) {
        LOG_ERROR("Failed to open, Surface or JVM is empty for hardware rendering");
        if (m_bridge) {
            m_bridge->onStreamOpened(false, MP_NATIVE_OPEN_ERROR_NO_SURFACE);
        }
        return;
    }

    m_open_time = now_time_ms();
    m_first_frame_arrived = false;

    RmPlaybackOptions opts;
    opts.setUrl(url.c_str());
    opts.setAutoPlay(autoPlay);
    opts.setSeekPos(seek_pos > 0 ? seek_pos : 0);
    opts.setAndroidSurface(m_surface);

    if (hardwareRendering) {
        opts.setDecoderType(RM_DECODE_TYPE_HARDWARE);
        opts.setFrameType(RM_FRAME_TYPE_GPU_Texture);
    } else {
        opts.setDecoderType(RM_DECODE_TYPE_SOFTWARE);
        opts.setFrameType(RM_FRAME_TYPE_CPU_RGBA32);
    }

    m_player->open(opts);
}

void NativeMediaPlayer::close() {
    if (m_player) m_player->close();
}

void NativeMediaPlayer::play() {
    if (m_player) m_player->play();
}

void NativeMediaPlayer::pause() {
    if (m_player) m_player->pause();
}

void NativeMediaPlayer::suspend() {
    if (m_player) m_player->suspend();
}

void NativeMediaPlayer::resume() {
    if (m_player) m_player->resume();
}

void NativeMediaPlayer::togglePlayPause() {
    if (!m_player) {
        return;
    }

    if (m_player->isPlaying()) {
        pause();
    } else {
        play();
    }
}

void NativeMediaPlayer::seek(int64_t posUs) {
    if (m_player) m_player->seek(posUs);
}

void NativeMediaPlayer::seekToOffset(int64_t offsetUs) {
    if (m_player) m_player->seekToOffset(offsetUs);
}

void NativeMediaPlayer::setSpeed(int32_t speed) {
    if (m_player) m_player->setSpeed(speed);
}

int32_t NativeMediaPlayer::getSpeed() const {
    return m_player ? m_player->getSpeed() : 1000;
}

void NativeMediaPlayer::setVolume(int32_t volume) {
    if (m_player) m_player->setVolume(volume);
}

int32_t NativeMediaPlayer::getVolume() const {
    return m_player ? m_player->getVolume() : 100;
}

int64_t NativeMediaPlayer::getPlaybackTime() const {
    return m_player ? m_player->getCurrentPlaybackTime() : 0;
}

int64_t NativeMediaPlayer::getDuration() const {
    return m_player ? m_player->getDuration() : 0;
}

bool NativeMediaPlayer::isPlaying() const {
    return m_player ? m_player->isPlaying() : false;
}

bool NativeMediaPlayer::isSuspended() const {
    return m_player ? m_player->isSuspended() : false;
}

bool NativeMediaPlayer::isOpened() const {
    return m_player ? m_player->isOpened() : false;
}
bool NativeMediaPlayer::isPlaybackFinished() const {
    return m_player ? m_player->isPlaybackFinished() : false;
}

int32_t NativeMediaPlayer::getVideoWidth() const {
    return m_player ? m_player->getVideoWidth() : 0;
}

int32_t NativeMediaPlayer::getVideoHeight() const {
    return m_player ? m_player->getVideoHeight() : 0;
}

std::string NativeMediaPlayer::getDebugRuntimeInfo() const {
    if (!m_player) {
        return "";
    }

    std::string str(64 * 1024, '\0');
    m_player->getDebugRuntimeInfo(const_cast<char*>(str.data()), str.size());
    return str;
}

std::string NativeMediaPlayer::getDebugFrameInfo() const {
    std::string info = format_str("fpts = %.3f, current = %.3f, duration = %.3f, buffering = %d%%, size = %dx%d",
                                  us2sec(m_last_frame_pts), us2sec(m_player->getCurrentPlaybackTime()),
                                  us2sec(m_player->getDuration()), m_last_buffering_percent,
                                  m_player->getVideoWidth(), m_player->getVideoHeight());

    auto* fmt = av_get_pix_fmt_name(m_last_frame_fmt);
    info += format_str("\nav_fmt = %s, frame = %s, decoder = %s, speed = %.2fx, volume = %d%%",
                       fmt ? fmt : "unknown",
                       frameTypeString(m_player->getFrameType()),
                       decoderTypeString(m_player->getDecodeType()),
                       speed_scale_i2d(m_player->getSpeed()),
                       m_player->getVolume()
                       );

    return info;
}

void NativeMediaPlayer::rebuildVideoDecoder(jobject surface) {
    if (m_player) {
        m_player->rebuildVideoDecoder(surface);
    }
}

void NativeMediaPlayer::setSurface(JNIEnv* jni_env, jobject surface) {
    LOG_INFO("Update surface, surface = %p", surface);

    if (jni_env == nullptr || surface == nullptr) {
        std::lock_guard<std::mutex> lock(m_windowMutex);
        releaseSurfaceNoLock();
        return;
    }

    ANativeWindow* window = ANativeWindow_fromSurface(jni_env, surface);
    {
        std::lock_guard<std::mutex> lock(m_windowMutex);
        releaseSurfaceNoLock();

        m_surface = jni_env->NewGlobalRef(surface);
        m_nativeWindow = window;
        if (m_nativeWindow) {
            m_surfaceWidth = ANativeWindow_getWidth(m_nativeWindow);
            m_surfaceHeight = ANativeWindow_getHeight(m_nativeWindow);
            LOG_INFO("Surface attached: %dx%d", m_surfaceWidth, m_surfaceHeight);
        }
    }
}

void NativeMediaPlayer::onSurfaceChanged(int width, int height) {
    std::lock_guard<std::mutex> lock(m_windowMutex);
    m_surfaceWidth = width;
    m_surfaceHeight = height;
}

void NativeMediaPlayer::releaseSurfaceNoLock() {
    if (m_surface) {
        AndroidUtils::releaseGlobalObjectRef(m_bridge->getJvm(), m_surface);
        m_surface = nullptr;
    }

    if (m_nativeWindow) {
        ANativeWindow_release(m_nativeWindow);
        m_nativeWindow = nullptr;
    }

    m_surfaceWidth = 0;
    m_surfaceHeight = 0;
}

void NativeMediaPlayer::renderCPUVideoFrame(const RmVideoFrame& frame) {
    if (!frame.is_cpu_memory_frame()
        || !frame.is_pix_format_rgba32()
        || !frame.buffer()
        || frame.width() <= 0
        || frame.height() <= 0) {
        return;
    }

    // Render CPU memory buffer
    ANativeWindow* window = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_windowMutex);
        window = m_nativeWindow;
        if (window) {
            ANativeWindow_acquire(window);
        }
    }

    if (window == nullptr) {
        return;
    }

    ANativeWindow_setBuffersGeometry(
            window,
            frame.width(),
            frame.height(),
            WINDOW_FORMAT_RGBA_8888);

    ANativeWindow_Buffer outBuffer;

    if (ANativeWindow_lock(window, &outBuffer, nullptr) == 0) {
        const uint8_t* src = static_cast<const uint8_t*>(frame.buffer());
        int srcStride = frame.linesize(0);
        uint8_t* dst = static_cast<uint8_t*>(outBuffer.bits);
        int dstStrideBytes = outBuffer.stride * 4;
        int copyBytes = frame.width() * 4;

        if (copyBytes > dstStrideBytes) {
            copyBytes = dstStrideBytes;
        }
        if (srcStride > 0 && copyBytes > srcStride) {
            copyBytes = srcStride;
        }

        for (int y = 0; y < frame.height(); ++y) {
            std::memcpy(dst + y * dstStrideBytes, src + y * srcStride, copyBytes);
        }
        ANativeWindow_unlockAndPost(window);
    }

    ANativeWindow_release(window);
}

// --- RmPlaybackObserver ---
void NativeMediaPlayer::onStreamOpened(RmPlayer* player, RmOpenError error, int code) {
    if (m_bridge) {
        m_bridge->onStreamOpened(static_cast<int>(error), code);
    }
}

void NativeMediaPlayer::onStreamClosed(RmPlayer* player, RmCloseReason reason, int error) {
    if (m_bridge) {
        m_bridge->onStreamClosed(static_cast<int>(reason), error);
    }
}

void NativeMediaPlayer::onSeekStarted(RmPlayer* player, int64_t pos) {
    if (m_bridge) {
        m_bridge->onSeekStarted(pos);
    }
}

void NativeMediaPlayer::onSeekFinished(RmPlayer* player, int64_t pos, bool success) {
    if (m_bridge) {
        m_bridge->onSeekFinished(pos, success);
    }
}

void NativeMediaPlayer::onBufferingStarted(RmPlayer* player) {
    m_last_buffering_percent = 0;
    if (m_bridge) {
        m_bridge->onBufferingStarted();
    }
}

void NativeMediaPlayer::onBufferingFinished(RmPlayer* player, bool success) {
    m_last_buffering_percent = 100;
    if (m_bridge) {
        m_bridge->onBufferingFinished(success);
    }
}

void NativeMediaPlayer::onBufferingProgress(RmPlayer* player, int percent) {
    m_last_buffering_percent = percent;
    if (m_bridge) {
        m_bridge->onBufferingProgress(percent);
    }
}

void NativeMediaPlayer::onPlayStateChanged(RmPlayer* player, bool paused) {
    if (m_bridge) {
        m_bridge->onPlayStateChanged(paused);
    }
}

void NativeMediaPlayer::onPositionChanged(RmPlayer* player, int64_t pos, int64_t duration) {
    if (m_bridge) {
        m_bridge->onPositionChanged(pos, duration);
    }
}

void NativeMediaPlayer::onPlaybackFinished(RmPlayer* player) {
    if (m_bridge) {
        m_bridge->onPlaybackFinished();
    }
}

void NativeMediaPlayer::onPlaybackWarning(RmPlayer* player, RmWarningType code) {
    if (m_bridge) {
        m_bridge->onPlaybackWarning(static_cast<int>(code));
    }
}

void NativeMediaPlayer::onVideoRenderedFrame(RmPlayer* player, RmVideoFrame frame) {
    if (!m_first_frame_arrived) {
        m_first_frame_arrived = true;
        LOG_INFO("First frame arrived, cost = %lld ms", now_time_ms() - m_open_time);
    }

    m_last_frame_pts = frame.pts();
    m_last_frame_fmt = frame.format();

    if (frame.is_cpu_memory_frame()) {
        renderCPUVideoFrame(frame);
    }

    // Release frame ASAP.
    frame.release();

    if (m_bridge) {
        m_bridge->onVideoFrameRendered();
    }
}