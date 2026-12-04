#pragma once

#include <jni.h>
#include <cstdint>
#include <mutex>

class MediaPlaybackBridge {
public:
    MediaPlaybackBridge(JavaVM* jvm, JNIEnv* jni_env, jobject player_obj);
    ~MediaPlaybackBridge();

    MediaPlaybackBridge(const MediaPlaybackBridge&) = delete;
    MediaPlaybackBridge& operator=(const MediaPlaybackBridge&) = delete;

    void onStreamOpened(int error, int code);
    void onStreamClosed(int reason, int error);
    void onSeekStarted(int64_t pos);
    void onSeekFinished(int64_t pos, bool success);
    void onBufferingStarted();
    void onBufferingFinished(bool success);
    void onBufferingProgress(int percent);
    void onPlayStateChanged(bool paused);
    void onPositionChanged(int64_t pos, int64_t duration);
    void onPlaybackFinished();
    void onPlaybackWarning(int code);
    void onVideoFrameRendered();

    JavaVM* getJvm() {
        return  m_jvm;
    }

private:
    void callVoidMethod(const char* methodName, const char* signature, ...);

private:
    mutable std::mutex m_mutex;
    JavaVM* m_jvm{nullptr};
    JNIEnv* m_jniEnv{nullptr};
    jobject m_playerObjGlobal{nullptr};
};