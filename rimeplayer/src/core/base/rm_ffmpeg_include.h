/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file contains FFmpeg-related header files.
 *******************************************************************/

#pragma once
#include "rm_foundation.h"

#ifdef RM_OS_WIN
#include <d3d11.h>
#endif

#ifdef RM_OS_ANDROID
#include <jni.h>
#endif

extern "C" {
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>

#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/hwcontext.h>
#include <libavutil/rational.h>
#include <libavutil/samplefmt.h>
#include <libavutil/channel_layout.h>
#include <libavutil/pixfmt.h>
#include <libavutil/avutil.h>
#include <libavutil/pixdesc.h>

#ifdef RM_OS_WIN
#include <libavutil/hwcontext_d3d11va.h>
#endif

#ifdef RM_OS_DARWIN
#include <CoreVideo/CVPixelBuffer.h> 
#endif

#ifdef RM_OS_ANDROID
#include <libavcodec/mediacodec.h>
#include "libavcodec/jni.h"
#endif
}
