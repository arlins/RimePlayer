// android_media_player.h
#pragma once
#include <jni.h>
#include <memory>
#include <mutex>
#include <string>
#include <android/native_window.h>
#include "rimeplayer/rm_player.h"
#include "media_playback_bridge.h"

using namespace NAMESPACE_RIME;

class NativeMediaPlayer : public RmPlaybackObserver {
public:
    NativeMediaPlayer(JavaVM* jvm, JNIEnv* jni_env, jobject player_obj);
    ~NativeMediaPlayer() override;

    NativeMediaPlayer(const NativeMediaPlayer&) = delete;
    NativeMediaPlayer& operator=(const NativeMediaPlayer&) = delete;

    void open(const std::string& url, bool autoPlay, bool hardwareRendering, int64_t seek_pos = 0);
    void close();
    void play();
    void pause();

    // Controls the overall pipeline state to prevent hardware decoding or
    // background execution issues on mobile platforms (e.g., iOS/Android).
    // Call suspend() before entering background, and resume() upon
    // returning to foreground.
    void suspend();
    void resume();

    void togglePlayPause();
    void seek(int64_t posUs);
    void seekToOffset(int64_t offsetUs);

    void setSpeed(int32_t speed);
    int32_t getSpeed() const;
    void setVolume(int32_t volume);
    int32_t getVolume() const;

    int64_t getPlaybackTime() const;
    int64_t getDuration() const;
    bool isPlaying() const;
    bool isSuspended() const;
    bool isOpened() const;
    bool isPlaybackFinished() const;
    int32_t getVideoWidth() const;
    int32_t getVideoHeight() const;
    std::string getDebugRuntimeInfo() const;
    std::string getDebugFrameInfo() const;

    void rebuildVideoDecoder(jobject surface);

public: // Surface
    void setSurface(JNIEnv* jni_env, jobject surface);
    void onSurfaceChanged(int width, int height);

private: // RmPlaybackObserver
    void onStreamOpened(RmPlayer* player, RmOpenError error, int code) override;
    void onStreamClosed(RmPlayer* player, RmCloseReason reason, int error) override;
    void onSeekStarted(RmPlayer* player, int64_t pos) override;
    void onSeekFinished(RmPlayer* player, int64_t pos, bool success) override;
    void onBufferingStarted(RmPlayer* player) override;
    void onBufferingFinished(RmPlayer* player, bool success) override;
    void onBufferingProgress(RmPlayer* player, int percent) override;
    void onPlayStateChanged(RmPlayer* player, bool paused) override;
    void onPositionChanged(RmPlayer* player, int64_t pos, int64_t duration) override;
    void onPlaybackFinished(RmPlayer* player) override;
    void onPlaybackWarning(RmPlayer* player, RmWarningType code) override;
    void onVideoRenderedFrame(RmPlayer* player, RmVideoFrame frame) override;

private:
    void releaseSurfaceNoLock();
    void renderCPUVideoFrame(const RmVideoFrame& frame);

private:
    std::unique_ptr<RmPlayer> m_player;
    std::unique_ptr<MediaPlaybackBridge> m_bridge;

    mutable std::mutex m_windowMutex;
    jobject m_surface = nullptr;
    ANativeWindow* m_nativeWindow{nullptr};
    int m_surfaceWidth{0};
    int m_surfaceHeight{0};

    bool m_first_frame_arrived{false};
    int64_t  m_open_time{0};
    int m_last_buffering_percent{0};
    int64_t m_last_frame_pts;
    AVPixelFormat m_last_frame_fmt;
};