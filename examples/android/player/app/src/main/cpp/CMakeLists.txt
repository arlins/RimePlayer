cmake_minimum_required(VERSION 3.22.1)
project("player")

set(FFMPEG_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/jniLibs/ffmpeg")
set(FFMPEG_INC_DIR "${FFMPEG_BASE_DIR}/include")
set(FFMPEG_LIB_DIR "${FFMPEG_BASE_DIR}/lib/${ANDROID_ABI}")
set(LOCAL_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/includes")
set(RMPLAYER_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../../rimeplayer/include")

# RmPlayer sources
set(RMPLAYER_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../../rimeplayer")
file(GLOB_RECURSE RMPLAYER_SOURCES CONFIGURE_DEPENDS
        "${RMPLAYER_ROOT}/*.c"
        "${RMPLAYER_ROOT}/*.cpp"
        "${RMPLAYER_ROOT}/*.h"
        "${RMPLAYER_ROOT}/*.hpp"
)
list(FILTER RMPLAYER_SOURCES EXCLUDE REGEX "[/\\\\](test|3rdparty)[/\\\\]")

# FFmpeg
add_library(avutil SHARED IMPORTED)
set_target_properties(avutil PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/libavutil.so"
)

add_library(swresample SHARED IMPORTED)
set_target_properties(swresample PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/libswresample.so"
)

add_library(swscale SHARED IMPORTED)
set_target_properties(swscale PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/libswscale.so"
)

add_library(avcodec SHARED IMPORTED)
set_target_properties(avcodec PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/libavcodec.so"
)

add_library(avformat SHARED IMPORTED)
set_target_properties(avformat PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/libavformat.so"
)

add_library(avfilter SHARED IMPORTED)
set_target_properties(avfilter PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/libavfilter.so"
)

add_library(${CMAKE_PROJECT_NAME} SHARED
        native-lib.cpp
        android_utils.h
        media_defs.h
        native_media_player.h
        native_media_player.cpp
        media_playback_bridge.h
        media_playback_bridge.cpp
)

target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE
        $<$<CONFIG:Release>:-O3>
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${RMPLAYER_SOURCES})

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
        ${FFMPEG_INC_DIR}
        ${LOCAL_INC_DIR}
        ${RMPLAYER_INC_DIR}
)

target_link_libraries(${CMAKE_PROJECT_NAME}
        avfilter
        avformat
        avcodec
        swscale
        swresample
        avutil
        android
        log
        EGL
        GLESv2
)