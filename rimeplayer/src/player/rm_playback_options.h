/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file is a wrapper for the parameters passed to the player
 *******************************************************************/

#pragma once
#include "rm_core_public.h"

#ifdef RM_OS_WIN
#include <windef.h>
#endif

NAMESPACE_RIME_BEGIN

struct RmPlaybackOptionsPrivate;
struct RmOpenOptions;

class RM_API RmPlaybackOptions {
public:
    RmPlaybackOptions();
    ~RmPlaybackOptions();

    RmPlaybackOptions(const RmPlaybackOptions& other);
    RmPlaybackOptions& operator=(const RmPlaybackOptions& other);
    RmPlaybackOptions(RmPlaybackOptions&& other);
    RmPlaybackOptions& operator=(RmPlaybackOptions&& other);

    void setUrl(const char* url);
    void getUrl(char* data, size_t len) const;

    void setAutoPlay(bool auto_play);
    bool isAutoPlay() const;

    void setAutoReconnect(bool enable);
    bool isAutoReconnect() const;

    void setSeekPos(int64_t pos);
    int64_t getSeekPos() const;

    void setFrameType(RmFrameType frame_type);
    RmFrameType getFrameType() const;

    void setDecoderType(RmDecodeType decoder_type);
    RmDecodeType getDecoderType() const;

    void setFormat(const char* fmt);
    void getFormat(char* data, size_t len) const;

    void setInputOption(const char* key, const char* value);
    void setAudioOption(const char* key, const char* value);
    void setVideoOption(const char* key, const char* value);

#ifdef RM_OS_WIN
    void setD3D11DeviceLuid(const LUID& luid);
    LUID getD3D11DeviceLuid() const;
#endif

#ifdef RM_OS_ANDROID
    static void setAndroidJavaVm(JavaVM* jvm);
    static JavaVM* getAndroidJavaVm();
    void setAndroidSurface(jobject surface);
    jobject getAndroidSurface() const;
#endif

private:
    friend RmOpenOptions toOpenOptions(const RmPlaybackOptions& opts);
    RmPlaybackOptionsPrivate* d;
};

NAMESPACE_RIME_END

// =================================
// Implements
// Move implements to .cpp if you need to build RmPlayer
// as a dynamic-link library.
// =================================

#include "../core/base/rm_types_public.h"
#include "../core/base/rm_types.h"
#include "../core/base/rm_utils_av.h"

NAMESPACE_RIME_BEGIN

struct RmPlaybackOptionsPrivate {
    RmOpenOptions opts;
};

inline RmPlaybackOptions::RmPlaybackOptions()
    : d(new RmPlaybackOptionsPrivate()) {

}

inline RmPlaybackOptions::~RmPlaybackOptions() {
    if (d) {
        delete d;
        d = nullptr;
    }
}

inline RmPlaybackOptions::RmPlaybackOptions(const RmPlaybackOptions& other)
    : d(other.d ? new RmPlaybackOptionsPrivate(*other.d) : nullptr) {
}

inline RmPlaybackOptions& RmPlaybackOptions::operator=(const RmPlaybackOptions& other) {
    if (this != &other) {
        if (d && other.d) {
            *d = *other.d;
        }
    }
    return *this;
}

inline RmPlaybackOptions::RmPlaybackOptions(RmPlaybackOptions&& other)
    : d(other.d) {
    other.d = nullptr;
}

inline RmPlaybackOptions& RmPlaybackOptions::operator=(RmPlaybackOptions&& other) {
    if (this != &other) {
        if (d) {
            delete d;
            d = nullptr;
        }
        d = other.d;
        other.d = nullptr;
    }
    return *this;
}

inline void RmPlaybackOptions::setUrl(const char* url) {
    if (d && url) {
        d->opts.url = url;
    }
}

inline void RmPlaybackOptions::getUrl(char* data, size_t len) const {
    if (d && data) {
        copy_str_to_cbuffer(d->opts.url, data, len);
    }
}

inline void RmPlaybackOptions::setAutoPlay(bool auto_play) {
    if (d) {
        d->opts.auto_play = auto_play;
    }
}

inline bool RmPlaybackOptions::isAutoPlay() const {
    if (d) {
        return d->opts.auto_play;
    }
    return false;
}

inline void RmPlaybackOptions::setAutoReconnect(bool enable) {
    if (d) {
        d->opts.auto_reconnect = enable;
    }
}

inline bool RmPlaybackOptions::isAutoReconnect() const {
    if (d) {
        return d->opts.auto_reconnect;
    }
    return false;
}

inline void RmPlaybackOptions::setSeekPos(int64_t pos) {
    if (d) {
        d->opts.seek_pos = pos;
    }
}

inline int64_t RmPlaybackOptions::getSeekPos() const {
    if (d) {
        return d->opts.seek_pos;
    }
    return 0;
}

inline void RmPlaybackOptions::setFrameType(RmFrameType frame_type) {
    if (d) {
        d->opts.frame_type = frame_type;
    }
}

inline RmFrameType RmPlaybackOptions::getFrameType() const {
    if (d) {
        return d->opts.frame_type;
    }
    return RM_FRAME_TYPE_NONE;
}

inline void RmPlaybackOptions::setDecoderType(RmDecodeType decoder_type) {
    if (d) {
        d->opts.decoder_type = decoder_type;
    }
}

inline RmDecodeType RmPlaybackOptions::getDecoderType() const {
    if (d) {
        return d->opts.decoder_type;
    }
    return RM_DECODE_TYPE_SOFTWARE;
}

inline void RmPlaybackOptions::setFormat(const char* fmt) {
    if (d && fmt) {
        d->opts.format = fmt;
    }
}

inline void RmPlaybackOptions::getFormat(char* data, size_t len) const {
    if (d && data) {
        copy_str_to_cbuffer(d->opts.format, data, len);
    }
}

inline void RmPlaybackOptions::setInputOption(const char* key, const char* value) {
    if (d && key && value) {
        d->opts.ff_open_input_opts[std::string(key)] = std::string(value);
    }
}

inline void RmPlaybackOptions::setAudioOption(const char* key, const char* value) {
    if (d && key && value) {
        d->opts.ff_open_audio_opts[std::string(key)] = std::string(value);
    }
}

inline void RmPlaybackOptions::setVideoOption(const char* key, const char* value) {
    if (d && key && value) {
        d->opts.ff_open_video_opts[std::string(key)] = std::string(value);
    }
}

#ifdef RM_OS_WIN
inline void RmPlaybackOptions::setD3D11DeviceLuid(const LUID& luid) {
    if (d) {
        d->opts.platform_opts.target_d3d11_device_luid = luid;
    }
}

inline LUID RmPlaybackOptions::getD3D11DeviceLuid() const {
    if (d) {
        return d->opts.platform_opts.target_d3d11_device_luid;
    }

    return LUID{ 0,0 };
}
#endif

#ifdef RM_OS_ANDROID
inline void RmPlaybackOptions::setAndroidJavaVm(JavaVM* jvm) {
    SetupGlobalJavaVM(jvm);
}

inline JavaVM* RmPlaybackOptions::getAndroidJavaVm() {
    return getGlobalJavaVM();
}

inline void RmPlaybackOptions::setAndroidSurface(jobject surface) {
    if (d) {
        d->opts.platform_opts.setAndroidSurface(surface);
    }
}

inline jobject RmPlaybackOptions::getAndroidSurface() const {
    if (d) {
        return d->opts.platform_opts.android_surface;
    }
    return nullptr;
}

#endif

NAMESPACE_RIME_END
