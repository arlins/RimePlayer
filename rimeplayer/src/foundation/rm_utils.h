/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements general utility functions.
 *******************************************************************/

#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#include <functional>
#include <algorithm>
#include <type_traits>
#include <atomic>
#include <sstream>
#include <iomanip>
#include <memory>
#include <codecvt>
#include "rm_macros.h"

#ifdef RM_OS_WIN
#include <windows.h>
#include <tchar.h> // for _T("")
#else // Unix
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <sys/stat.h>
#include <errno.h>
#endif

#if defined(RM_OS_DARWIN)
#include <mach/mach.h>
#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#include <os/log.h> // os_log
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <sys/qos.h>

extern "C" {
    int pthread_set_qos_class_np(pthread_t __pthread, qos_class_t __qos_class, int __relative_priority);
}

#endif // RM_OS_DARWIN

#if defined(RM_OS_ANDROID)
#include <sys/resource.h> // Android
#include <android/log.h>
#endif // RM_OS_ANDROID

NAMESPACE_RIME_BEGIN

template<typename T, typename... Args>
inline std::shared_ptr<T> make_shared_ptr(Args&&... args) {
    return std::shared_ptr<T>(new T(std::forward<Args>(args)...));
}

template<typename T, typename... Args>
std::unique_ptr<T> make_unique_ptr(Args&&... args) {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

template <typename T>
constexpr const T& clamp_value(const T& v, const T& lo, const T& hi) {
    return (v < lo) ? lo : (hi < v) ? hi : v;
}

template<typename ... Args>
inline std::string format_str(const std::string& format, Args&&... args) {
#if defined(RM_COMPILER_CLANG)
    RM_DISABLE_WARNING_PUSH
    RM_DISABLE_WARNING("-Wformat-security")
#endif
    int size = std::snprintf(nullptr, 0, format.c_str(), std::forward<Args>(args) ...); // Calc size
#if defined(RM_COMPILER_CLANG)
    RM_DISABLE_WARNING_POP
#endif

    if (size < 0) {
        return std::string(); // Failed
    }

    std::vector<char> buf(size + 1); // Extra space for '\0'
#if defined(RM_COMPILER_CLANG)
    RM_DISABLE_WARNING_PUSH
        RM_DISABLE_WARNING("-Wformat-security")
#endif
    std::snprintf(buf.data(), buf.size(), format.c_str(), std::forward<Args>(args) ...);
#if defined(RM_COMPILER_CLANG)
    RM_DISABLE_WARNING_POP
#endif

    return std::string(buf.data(), size); // We don't want the '\0' inside
}

// String replacement for string
inline std::string str_replace(const std::string& _str, const std::string& from, const std::string& to) {
    size_t pos = 0;
    std::string str = _str;

    while ((pos = str.find(from, pos)) != std::string::npos) {
        str.replace(pos, from.length(), to);
        pos += to.length();
    }

    return str;
}

inline size_t copy_str_to_cbuffer(const std::string& src, char* data, size_t len) {
    if (data == nullptr || len == 0) {
        return 0;
    }

    const size_t copy_len = std::min<size_t>(src.size(), len - 1);
    if (copy_len > 0) {
        std::memcpy(data, src.data(), copy_len);
    }
    data[copy_len] = '\0';

    return copy_len;
}

// String to wstring
inline std::wstring str2wstr(const std::string& str) {
    try {
        std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
        return converter.from_bytes(str);
    } catch (...) {
        return L""; // Failed
    }
}

// WString to string
inline std::string wstr2str(const std::wstring& wstr) {
    try {
        std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
        std::string utf8_str = converter.to_bytes(wstr);
        return utf8_str;
    } catch (...) {
        return ""; // Failed
    }
}

// Print console log
inline void console_log(const std::string& str) {
#ifdef RM_OS_WIN
    std::wstring wstr = str2wstr(str);
    ::OutputDebugStringW(wstr.c_str());
#elif defined(RM_OS_DARWIN)
    os_log(OS_LOG_DEFAULT, "%s", str.c_str());
#elif defined(RM_OS_ANDROID)
    __android_log_print(ANDROID_LOG_INFO, "", "%s", str.c_str());
#else
    fprintf(stderr, "%s", str.c_str());
#endif
}

template<typename ... Args>
inline void console_log_args(const std::string& format, Args&&... args) {
    std::string s = format_str(format, std::forward<Args>(args)...);
    console_log(s);
}

inline std::string to_lower(const std::string& s) {
    std::string str(s);
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);
    return str;
}

inline bool is_little_endian() {
    constexpr uint16_t kTest = 0x0001;
    return *reinterpret_cast<const uint8_t*>(&kTest) == 0x01;
}

template <typename T>
inline const char* unknown_enum_str(T t) {
    static_assert(std::is_enum<T>::value || std::is_integral<T>::value,
        "T must be an enum type/integral");

    static constexpr int SlotCount = 10;
    static constexpr char kPrefix[] = "Unknown-0x";
    static constexpr size_t kPrefixLen = sizeof(kPrefix) - 1;
    static constexpr char kHex[] = "0123456789ABCDEF";
    static constexpr size_t kBytes = sizeof(T);
    static constexpr size_t kBufSize = kPrefixLen + kBytes * 2 + 1;

    static thread_local char buffers[SlotCount][kBufSize];
    static thread_local size_t next_slot = 0;

    char* buffer = buffers[next_slot];
    next_slot = (next_slot + 1) % SlotCount;

    std::memcpy(buffer, kPrefix, kPrefixLen);

    const auto* raw = reinterpret_cast<const unsigned char*>(&t);
    const bool little = is_little_endian();

    for (size_t i = 0; i < kBytes; ++i) {
        const size_t byte_idx = little ? (kBytes - 1 - i) : i;
        const unsigned char byte = raw[byte_idx];
        buffer[kPrefixLen + i * 2] = kHex[(byte >> 4) & 0x0F];
        buffer[kPrefixLen + i * 2 + 1] = kHex[byte & 0x0F];
    }
    buffer[kPrefixLen + kBytes * 2] = '\0';

    return buffer;
}

inline int64_t now_time_us() {
    auto now = std::chrono::high_resolution_clock::now();
    long long time = std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
    return time;
}

// Get now time
template <typename TimeUnit = std::chrono::milliseconds>
inline long long now_time_ms() {
    auto now = std::chrono::high_resolution_clock::now();
    long long time = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    return time;
}

template <typename TimePoint, typename TimeUnit = std::chrono::milliseconds>
inline long long time_to_longlong(TimePoint t) {
    long long time = std::chrono::duration_cast<TimeUnit>(t.time_since_epoch()).count();
    return time;
}

inline double us2sec(int64_t us) {
    return us / double(1000 * 1000);
}

inline int64_t us2ms(int64_t us) {
    return us / 1000;
}

inline int64_t ms2us(int64_t ms) {
    return ms * 1000;
}

inline double ms2sec(int64_t ms) {
    return ms / double(1000);
}

inline int64_t sec2ms(double sec) {
    return static_cast<int64_t>(sec * 1000);
}

inline int64_t sec2us(double sec) {
    return static_cast<int64_t>(sec * 1000 * 1000);
}

inline std::string thread_id_str(std::thread::id tid, bool hex = false, int width = 0) {
    std::ostringstream oss;
    if (hex) {
        oss << std::hex;
    }
    if (width > 0) {
        oss << std::setw(width) << std::setfill('0');
    }

    oss << tid;
    return oss.str();
}

inline std::string this_thread_id(bool hex = false, int width = 0) {
    return thread_id_str(std::this_thread::get_id(), hex, width);
}

inline void thread_sleep_ms(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

inline void thread_sleep_us(int us) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}

// ==============================
// Thread Priority
// ==============================

enum class ThreadPriority {
    Low,
    Normal,
    High,
    VeryHigh
};

#if defined(RM_OS_WIN)
inline int priority_to_windows_value(ThreadPriority priority) {
    switch (priority) {
        case ThreadPriority::Low:			return THREAD_PRIORITY_BELOW_NORMAL;
        case ThreadPriority::Normal:		return THREAD_PRIORITY_NORMAL;
        case ThreadPriority::High:			return THREAD_PRIORITY_ABOVE_NORMAL;
        case ThreadPriority::VeryHigh:	return THREAD_PRIORITY_HIGHEST;
        default:										return THREAD_PRIORITY_NORMAL;
    }
}
#endif // RM_OS_WIN

#if defined(RM_OS_DARWIN)
inline qos_class_t priority_to_apple_qos_class(ThreadPriority priority) {
    switch (priority) {
        case ThreadPriority::Low:			return QOS_CLASS_UTILITY;
        case ThreadPriority::Normal:		return QOS_CLASS_DEFAULT;
        case ThreadPriority::High:			return QOS_CLASS_USER_INITIATED;
        case ThreadPriority::VeryHigh:	return QOS_CLASS_USER_INTERACTIVE;
        default:										return QOS_CLASS_DEFAULT;
    }
}
#endif // RM_OS_DARWIN

#if defined(RM_OS_ANDROID)
inline int priority_to_android_value(ThreadPriority priority) {
    // level: -20 (high) ~ 19 (low)
    switch (priority) {
        case ThreadPriority::Low:			return 10;
        case ThreadPriority::Normal:		return 0;
        case ThreadPriority::High:			return -8;
        case ThreadPriority::VeryHigh:	return -16;
        default:										return 0;

    }
}
#endif // RM_OS_ANDROID

#if defined(RM_OS_UNIX)
inline int priority_to_unix_value(ThreadPriority priority) {
    int min_prio = sched_get_priority_min(SCHED_OTHER);
    int max_prio = sched_get_priority_max(SCHED_OTHER);
    if (max_prio <= min_prio) {
        return 0;
    }

    int range = max_prio - min_prio;
    switch (priority) {
        case ThreadPriority::Low:			return min_prio + range * 1 / 4;
        case ThreadPriority::Normal:		return min_prio + range * 2 / 4;
        case ThreadPriority::High:			return min_prio + range * 3 / 4;
        case ThreadPriority::VeryHigh:	return max_prio;
        default:										return min_prio + range * 2 / 4;
    }
}
#endif // RM_OS_UNIX

inline bool set_thread_priority(std::thread& thread, ThreadPriority priority) {
    if (!thread.joinable()) {
        RM_ASSERT_M(false, "Thread must be joinable");
        return false;
    }

#if defined(RM_OS_WIN)
    HANDLE handle = thread.native_handle();
    return SetThreadPriority(handle, priority_to_windows_value(priority)) != 0;
#elif defined(RM_OS_DARWIN)
    pthread_t handle = thread.native_handle();
    qos_class_t qos = priority_to_apple_qos_class(priority);
    return pthread_set_qos_class_np(handle, qos, 0) == 0;
#elif defined(RM_OS_UNIX)
    pthread_t handle = thread.native_handle();
    sched_param param;
    param.sched_priority = priority_to_unix_value(priority);
    return pthread_setschedparam(handle, SCHED_OTHER, &param) == 0;
#else
    RM_ASSERT_M(false, "Unsupported OS, unable to set thread priority");
    return false;
#endif
}

inline bool set_current_thread_priority(ThreadPriority priority) {
#if defined(RM_OS_WIN)
    return SetThreadPriority(GetCurrentThread(), priority_to_windows_value(priority)) != 0;
#elif defined(RM_OS_DARWIN)
    qos_class_t qos = priority_to_apple_qos_class(priority);
    return pthread_set_qos_class_self_np(qos, 0) == 0;
#elif defined(RM_OS_ANDROID)
    // nice: -20 (high) ~ 19 (low)。
    int nice_value = priority_to_android_value(priority);
    return setpriority(PRIO_PROCESS, 0, nice_value) == 0;
#elif defined(RM_OS_UNIX)
    sched_param param;
    param.sched_priority = priority_to_unix_value(priority);
    return pthread_setschedparam(pthread_self(), SCHED_OTHER, &param) == 0;
#else
    RM_ASSERT_M(false, "Unsupported OS, unable to set current thread priority");
    return false;
#endif
}

NAMESPACE_RIME_END

