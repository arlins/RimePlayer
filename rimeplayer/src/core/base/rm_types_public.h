/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file defines the types provided for external use.
 *******************************************************************/

#pragma once
#include "../../foundation/rm_macros.h"

// =====================================
// Public types
// =====================================

NAMESPACE_RIME_BEGIN

// RmFrameType
enum RmFrameType {
    RM_FRAME_TYPE_NONE,
    RM_FRAME_TYPE_GPU_Texture,
    RM_FRAME_TYPE_CPU_YUV420P,
    RM_FRAME_TYPE_CPU_BGR24,
    RM_FRAME_TYPE_CPU_BGRA32,
    RM_FRAME_TYPE_CPU_RGBA32,
    RM_FRAME_TYPE_CPU_ARGB32
};

// RmDecodeType
enum RmDecodeType {
    RM_DECODE_TYPE_SOFTWARE,
    RM_DECODE_TYPE_HARDWARE
};

// RmOpenError
enum RmOpenError {
    RM_OPEN_ERROR_NONE = 0,
    RM_OPEN_ERROR_INVALID_PARAMS,
    RM_OPEN_ERROR_STREAM_OPEN_FAILED,
    RM_OPEN_ERROR_INVALID_VIDEO_STREAM,
    RM_OPEN_ERROR_VIDEO_DECODER_INIT_FAILED,
    RM_OPEN_ERROR_VIDEO_RENDERER_INIT_FAILED,
    RM_OPEN_ERROR_INVALID_AUDIO_STREAM,
    RM_OPEN_ERROR_AUDIO_DECODER_INIT_FAILED,
    RM_OPEN_ERROR_AUDIO_RENDERER_INIT_FAILED,
    RM_OPEN_ERROR_CLOSED_DURING_OPEN
};

// RmWarningType
enum RmWarningType {
    RM_WARNING_NONE
};

// RmCloseReason
enum RmCloseReason {
    RM_CLOSE_REASON_USER_ABORT,
    RM_CLOSE_REASON_OPEN_FAILED,
    RM_CLOSE_REASON_READ_STREAM_ERROR,
    RM_CLOSE_REASON_NETWORK_ERROR,
    RM_CLOSE_REASON_AUDIO_DECODE_ERROR,
    RM_CLOSE_REASON_VIDEO_DECODE_ERROR,
    RM_CLOSE_REASON_REBUILD_VIDEO_DECODE_ERROR
};

NAMESPACE_RIME_END
