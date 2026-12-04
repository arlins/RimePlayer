#include <cstdarg>
#include <android/log.h>
#include "media_playback_bridge.h"
#include "media_defs.h"
#include "android_utils.h"

using  namespace AndroidUtils;

MediaPlaybackBridge::MediaPlaybackBridge(JavaVM* jvm, JNIEnv* jni_env, jobject player_obj)
        : m_jvm(jvm), m_jniEnv(jni_env) {
    JNIEnv* env = m_jniEnv;
    if (!env && m_jvm) {
        m_jvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    }
    if (env && player_obj) {
        m_playerObjGlobal = env->NewGlobalRef(player_obj);
    }
}

MediaPlaybackBridge::~MediaPlaybackBridge() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_playerObjGlobal) {
        ScopedJniEnv scopedEnv(m_jvm);
        JNIEnv* env = scopedEnv.env ? scopedEnv.env : m_jniEnv;
        if (env) {
            env->DeleteGlobalRef(m_playerObjGlobal);
        }
        m_playerObjGlobal = nullptr;
    }
    m_jniEnv = nullptr;
    m_jvm = nullptr;
}

void MediaPlaybackBridge::callVoidMethod(const char* methodName, const char* signature, ...) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_jvm || !m_playerObjGlobal || !methodName || !signature) {
        return;
    }

    ScopedJniEnv scopedEnv(m_jvm);
    JNIEnv* env = scopedEnv.env;
    if (!env) {
        LOG_ERROR("Failed to obtain JNIEnv for method: %s", methodName);
        return;
    }

    jclass clazz = env->GetObjectClass(m_playerObjGlobal);
    if (!clazz) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        LOG_ERROR("GetObjectClass failed for method: %s", methodName);
        return;
    }

    jmethodID methodId = env->GetMethodID(clazz, methodName, signature);
    env->DeleteLocalRef(clazz);
    if (!methodId) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        LOG_ERROR("GetMethodID failed: %s %s", methodName, signature);
        return;
    }

    va_list args;
    va_start(args, signature);
    env->CallVoidMethodV(m_playerObjGlobal, methodId, args);
    va_end(args);

    if (env->ExceptionCheck()) {
        LOG_ERROR("Exception occurred while calling Java method: %s", methodName);
        env->ExceptionClear();
    }
}

void MediaPlaybackBridge::onStreamOpened(int error, int code) {
    callVoidMethod("onStreamOpenedFromNative", "(II)V",
                   static_cast<jint>(error),
                   static_cast<jint>(code));
}

void MediaPlaybackBridge::onStreamClosed(int reason, int error) {
    callVoidMethod("onStreamClosedFromNative", "(II)V",
                   static_cast<jint>(reason),
                   static_cast<jint>(error));
}

void MediaPlaybackBridge::onSeekStarted(int64_t pos) {
    callVoidMethod("onSeekStartedFromNative", "(J)V",
                   static_cast<jlong>(pos));
}

void MediaPlaybackBridge::onSeekFinished(int64_t pos, bool success) {
    callVoidMethod("onSeekFinishedFromNative", "(JZ)V",
                   static_cast<jlong>(pos),
                   success ? JNI_TRUE : JNI_FALSE);
}

void MediaPlaybackBridge::onBufferingStarted() {
    callVoidMethod("onBufferingStartedFromNative", "()V");
}

void MediaPlaybackBridge::onBufferingFinished(bool success) {
    callVoidMethod("onBufferingFinishedFromNative", "(Z)V",
                   success ? JNI_TRUE : JNI_FALSE);
}

void MediaPlaybackBridge::onBufferingProgress(int percent) {
    callVoidMethod("onBufferingProgressFromNative", "(I)V",
                   static_cast<jint>(percent));
}

void MediaPlaybackBridge::onPlayStateChanged(bool paused) {
    callVoidMethod("onPlayStateChangedFromNative", "(Z)V",
                   paused ? JNI_TRUE : JNI_FALSE);
}

void MediaPlaybackBridge::onPositionChanged(int64_t pos, int64_t duration) {
    callVoidMethod("onPositionChangedFromNative", "(JJ)V",
                   static_cast<jlong>(pos),
                   static_cast<jlong>(duration));
}

void MediaPlaybackBridge::onPlaybackFinished() {
    callVoidMethod("onPlaybackFinishedFromNative", "()V");
}

void MediaPlaybackBridge::onPlaybackWarning(int code) {
    callVoidMethod("onPlaybackWarningFromNative", "(I)V",
                   static_cast<jint>(code));
}

void MediaPlaybackBridge::onVideoFrameRendered() {
    callVoidMethod("onVideoFrameRenderedFromNative", "()V");
}