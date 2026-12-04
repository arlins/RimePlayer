/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file defines macros related to the player kernel.
 *******************************************************************/

#pragma once
#include "rm_foundation.h"
#include "rm_ffmpeg_include.h"

// =====================================
// Internals
// =====================================

// Log
#define RM_FORCE_ENABLE_LOG
#if defined(RM_DEBUG) || defined(RM_FORCE_ENABLE_LOG)
    #define RM_LOG_IMPL(level, fmt, ...) ::rime::console_log_args("[RM] " level " " fmt, ##__VA_ARGS__)
    #define RM_LOGERROR(fmt, ...) RM_LOG_IMPL("[ERROR]", fmt, ##__VA_ARGS__)
    #define RM_LOGWARN(fmt, ...)  RM_LOG_IMPL("[WARNING]", fmt, ##__VA_ARGS__)
    #define RM_LOGINFO(fmt, ...)  RM_LOG_IMPL("[INFO]", fmt, ##__VA_ARGS__)
    #define RM_LOGDEBUG(fmt, ...) RM_LOG_IMPL("[DEBUG]", fmt, ##__VA_ARGS__)
#else
    #define RM_LOG_IMPL(level, ...)
    #define RM_LOGERROR(...)
    #define RM_LOGWARN(...)
    #define RM_LOGINFO(...)
    #define RM_LOGDEBUG(...)
#endif

#define RM_CHANNEL_MONO 1
#define RM_CHANNEL_STEREO 2

#define RM_TIME_BASE_US AV_TIME_BASE
#define RM_TIME_BASE_Q_US AVRational{ 1, RM_TIME_BASE_US }

#define RM_TIME_BASE_MS 1000
#define RM_TIME_BASE_Q_MS AVRational{ 1, RM_TIME_BASE_MS }

#define RM_DEFAULT_FRAME_RATE 30
#define RM_DEFAULT_VIDEO_FRAME_DURATION 33333 // 33 ms
#define RM_DEFAULT_AUDIO_FRAME_DURATION 20000 // 20 ms

#define RM_MIN_SPEED 250 // 0.25x
#define RM_MAX_SPEED 4000 // 4.0x
#define RM_SPEED_UNIT 1000
#define RM_SPEED_1X 1000

// RM_DEFAULT_SOFTWARE_FRAME_TYPE
#ifdef RM_OS_ANDROID
#define RM_DEFAULT_SOFTWARE_FRAME_TYPE RM_FRAME_TYPE_CPU_RGBA32
#else
#define RM_DEFAULT_SOFTWARE_FRAME_TYPE RM_FRAME_TYPE_CPU_BGRA32
#endif

// =====================================
// Profiler
// =====================================

// Enable video renderer evaluator for testing
 //#define RM_ENABLE_VIDEO_RENDERER_EVAL 1

// =====================================
// Configures
// =====================================

#define RM_MAX_BUFFER_DURATION 3*1000 // 3s
#define RM_MAX_BUFFER_BYTE_SIZE 30 * 1024 * 1024 // 30MB
#define RM_PLAYABLE_DURATION 2*1000 // 2s
#define RM_CHECK_BUFFERING_THRESHOLD 500 // 500ms

#define RM_DEFAULT_VIDEO_FRAME_QUEUE_SIZE 5
#define RM_DEFAULT_VIDEO_PACKET_QUEUE_SIZE 30
#define RM_DEFAULT_AUDIO_PACKET_QUEUE_SIZE 60
#define RM_DEFAULT_AUDIO_BUFFER_DURATION 1.0f

#define RM_PAUSE_SLEEP_TIME 10 // 10ms
#define RM_SUSPEND_SLEEP_TIME 10 // 10ms
#define RM_VIDEO_DECODING_POP_TIMEOUT 10 // 10ms
#define RM_AUDIO_DECODING_POP_TIMEOUT 10 // 10ms
#define RM_SPEED_SWITCH_BACKOFF 50 // 50ms

#define RM_UPDATE_PROCESS_TIME_INTERVAL 100 // ms

#define RM_DEFAULT_AVPACKET_POOL_SIZE 5000
#define RM_DEFAULT_AVFRAME_POOL_SIZE 30

#define RM_SEND_PACKET_EAGAIN_MAX_RETRY_COUNT 10
#define RM_MAX_NETWORK_ERROR_TIMES 10

// RM_ERROR
#define RM_ERROR_NONE 0
#define RM_ERROR_BASE (-10000)
#define RM_ERROR_FATAL (RM_ERROR_BASE - 1)
#define RM_ERROR_WARNNING (RM_ERROR_BASE - 2)

#define RM_ERROR_HW_TRANSFER_DATA (RM_ERROR_BASE - 3)
#define RM_ERROR_ALLOC_AVFRAME (RM_ERROR_BASE - 4)
#define RM_ERROR_GET_BUFFER (RM_ERROR_BASE - 5)
#define RM_ERROR_UPDATE_SWSCONTEXT (RM_ERROR_BASE - 6)
