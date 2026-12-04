#pragma once
#include "rimeplayer/rm_player.h"

#define LOG_INFO(fmt, ...) RM_LOGINFO("[RM] [NativeMediaPlayer] " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) RM_LOGERROR("[RM] [NativeMediaPlayer] " fmt "\n", ##__VA_ARGS__)

#define MP_NATIVE_OPEN_ERROR_INPUT_PARAMS_INVALID  1000
#define MP_NATIVE_OPEN_ERROR_NO_SURFACE 1001