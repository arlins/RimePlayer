#include <jni.h>
#include <string>
#include "native_media_player.h"

namespace {
    JavaVM* g_jvm = nullptr;
}

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        return JNI_ERR;
    }

    return JNI_VERSION_1_6;
}

JNIEXPORT jlong JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeCreatePlayer(JNIEnv* env, jobject thiz, jobject playerObj) {
    if (env == nullptr || g_jvm == nullptr) {
        return 0;
    }

    jobject targetObj = (playerObj != nullptr) ? playerObj : thiz;
    auto* player = new NativeMediaPlayer(g_jvm, env, targetObj);
    return reinterpret_cast<jlong>(player);
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeDestroyPlayer(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) {
        delete player;
    }
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSetSurface(JNIEnv* env, jobject thiz, jlong playerHandle, jobject surface) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (!player) {
        return;
    }

    if (surface != nullptr) {
        player->setSurface(env, surface);
    } else {
        player->setSurface(nullptr, nullptr);
    }
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSurfaceChanged(JNIEnv* env, jobject thiz, jlong playerHandle, jint width, jint height) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) {
        player->onSurfaceChanged(width, height);
    }
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeOpen(JNIEnv* env, jobject thiz, jlong playerHandle, jstring url, jboolean autoPlay, jboolean hardwareRendering, jlong seek_pos) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (!player || !url) {
        return;
    }

    const char* cUrl = env->GetStringUTFChars(url, nullptr);
    if (cUrl) {
        player->open(cUrl, autoPlay == JNI_TRUE, hardwareRendering == JNI_TRUE, seek_pos);
        env->ReleaseStringUTFChars(url, cUrl);
    }
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeClose(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->close();
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativePlay(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->play();
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativePause(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->pause();
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSuspend(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->suspend();
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeResume(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->resume();
}


JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeTogglePlayPause(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->togglePlayPause();
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSeek(JNIEnv* env, jobject thiz, jlong playerHandle, jlong posUs) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->seek(static_cast<int64_t>(posUs));
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSeekToOffset(JNIEnv* env, jobject thiz, jlong playerHandle, jlong offsetUs) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->seekToOffset(static_cast<int64_t>(offsetUs));
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSetSpeed(JNIEnv* env, jobject thiz, jlong playerHandle, jint speed) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->setSpeed(static_cast<int32_t>(speed));
}

JNIEXPORT jint JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetSpeed(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return player ? static_cast<jint>(player->getSpeed()) : 1000;
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeSetVolume(JNIEnv* env, jobject thiz, jlong playerHandle, jint volume) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player) player->setVolume(static_cast<int32_t>(volume));
}

JNIEXPORT jint JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetVolume(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return player ? static_cast<jint>(player->getVolume()) : 100;
}

JNIEXPORT jlong JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetPlaybackTime(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return player ? static_cast<jlong>(player->getPlaybackTime()) : 0L;
}

JNIEXPORT jlong JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetDuration(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return player ? static_cast<jlong>(player->getDuration()) : 0L;
}

JNIEXPORT jboolean JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeIsPlaying(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return (player && player->isPlaying()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeIsSuspended(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return (player && player->isSuspended()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeIsOpened(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return (player && player->isOpened()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeIsPlaybackFinished(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return (player && player->isPlaybackFinished()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetVideoWidth(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return player ? static_cast<jint>(player->getVideoWidth()) : 0;
}

JNIEXPORT jint JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetVideoHeight(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    return player ? static_cast<jint>(player->getVideoHeight()) : 0;
}

JNIEXPORT jstring JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetDebugRuntimeInfo(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player == nullptr) {
        return nullptr;
    }

    std::string info = player->getDebugRuntimeInfo();
    return env->NewStringUTF(info.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeGetFrameDebugInfo(JNIEnv* env, jobject thiz, jlong playerHandle) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player == nullptr) {
        return nullptr;
    }

    std::string info = player->getDebugFrameInfo();
    return env->NewStringUTF(info.c_str());
}

JNIEXPORT void JNICALL
Java_com_example_player_AndroidMediaPlayer_nativeRebuildVideoDecoder(JNIEnv* env, jobject thiz, jlong playerHandle, jobject surface) {
    auto* player = reinterpret_cast<NativeMediaPlayer*>(playerHandle);
    if (player == nullptr) {
        return;
    }

    if (surface != nullptr) {
        player->rebuildVideoDecoder(surface);
    }
}

} // extern "C"