#pragma once

#include <jni.h>

namespace AndroidUtils {

struct ScopedJniEnv {
    JavaVM* jvm{nullptr};
    JNIEnv* env{nullptr};
    bool attached{false};

    explicit ScopedJniEnv(JavaVM* vm) : jvm(vm) {
        if (!jvm) {
            return;
        }
        jint status = jvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
        if (status == JNI_OK) {
            return;
        }
        if (status == JNI_EDETACHED) {
            if (jvm->AttachCurrentThread(&env, nullptr) == JNI_OK && env != nullptr) {
                attached = true;
            } else {
                env = nullptr;
            }
        } else {
            env = nullptr;
        }
    }

    ~ScopedJniEnv() {
        if (attached && jvm) {
           jvm->DetachCurrentThread();
       }
    }

    ScopedJniEnv(const ScopedJniEnv&) = delete;
    ScopedJniEnv& operator=(const ScopedJniEnv&) = delete;
};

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

}