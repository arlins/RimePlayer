/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements utility functions related to Android.
 *******************************************************************/

#pragma once
#include "rm_foundation.h"
#include "rm_ffmpeg_include.h"

#ifdef RM_OS_ANDROID

NAMESPACE_RIME_BEGIN

inline JavaVM*& getWriteableGlobalJavaVM() {
    static JavaVM* g_jvm = nullptr;
    return g_jvm;
}

inline JavaVM* getGlobalJavaVM() {
    return getWriteableGlobalJavaVM();
}

inline void SetupGlobalJavaVM(JavaVM* jvm) {
    getWriteableGlobalJavaVM() = jvm;
    av_jni_set_java_vm(jvm, nullptr);
}

inline jobject acquireGlobalObjectRef(JavaVM* jvm, jobject global_obj) {
    if (!global_obj || !jvm) {
        return nullptr;
    }

    JNIEnv* env = nullptr;
    bool attached = false;
    jint res = jvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (res == JNI_EDETACHED) {
        if (jvm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            attached = true;
        } else {
            env = nullptr;
        }
    }

    jobject obj = nullptr;
    if (env) {
        obj = env->NewGlobalRef(global_obj);
    }

    if (attached) {
        jvm->DetachCurrentThread();
    }

    return obj;
}

inline jobject acquireGlobalObjectRef(jobject global_obj) {
    return acquireGlobalObjectRef(getGlobalJavaVM(), global_obj);
}

inline void releaseGlobalObjectRef(JavaVM* jvm, jobject& global_obj) {
    if (!global_obj || !jvm) {
        return;
    }

    JNIEnv* env = nullptr;
    bool attached = false;
    jint res = jvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (res == JNI_EDETACHED) {
        if (jvm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            attached = true;
        } else {
            env = nullptr;
        }
    }

    if (env) {
        env->DeleteGlobalRef(global_obj);
    }
    global_obj = nullptr;

    if (attached) {
        jvm->DetachCurrentThread();
    }
}

inline void releaseGlobalObjectRef(jobject& global_obj) {
    releaseGlobalObjectRef(getGlobalJavaVM(), global_obj);
}

inline int releaseHwMediaCodecBuffer(AVMediaCodecBuffer* buffer, bool render) {
    if (buffer != nullptr) {
        return av_mediacodec_release_buffer(buffer, render ? 1 : 0);
    }
    return  -1;
}

inline const AVCodec* findAndroidHwDecoderById(AVCodecID codec_id) {
    void* opaque = nullptr;
    const AVCodec* c = nullptr;

    while ((c = av_codec_iterate(&opaque))) {
        if (!av_codec_is_decoder(c) || c->id != codec_id) {
            continue;
        }

        for (int i = 0;; ++i) {
            const AVCodecHWConfig* cfg = avcodec_get_hw_config(c, i);
            if (!cfg) {
                break;
            }
            if (cfg->device_type == AV_HWDEVICE_TYPE_MEDIACODEC) {
                return c;
            }
        }

        if (c->name && std::strstr(c->name, "_mediacodec") != nullptr) {
            return c;
        }
    }
    return nullptr;
}

NAMESPACE_RIME_END

#endif // RM_OS_ANDROID