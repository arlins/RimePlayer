set(TARGET_NAME player)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(
    -DUNICODE 
    -D_UNICODE 
    -DWINVER=0x0601 
    -D_WIN32_WINNT=0x0601
)

# RmPlayer sources
set(RMPLAYER_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../rimeplayer/src")
file(GLOB_RECURSE RMPLAYER_SOURCES CONFIGURE_DEPENDS
    "${RMPLAYER_ROOT}/*.c"
    "${RMPLAYER_ROOT}/*.cpp"
    "${RMPLAYER_ROOT}/*.h"
    "${RMPLAYER_ROOT}/*.hpp"
)
list(FILTER RMPLAYER_SOURCES EXCLUDE REGEX "[/\\\\](test|3rdparty)[/\\\\]")

set(SOURCE_FILES
    main.cpp
	coperation_queue.h
    win_utils.h
    dx11window.h
    dx11window2.h
    gdiwindow.h
	player_control_view.h
	media_player.h
)

add_executable(${TARGET_NAME} WIN32 ${SOURCE_FILES})

# RmPlayer include
target_sources(${TARGET_NAME} PRIVATE ${RMPLAYER_SOURCES})
target_include_directories(${TARGET_NAME} PRIVATE "${RMPLAYER_ROOT}")

set(_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../bin/$<$<CONFIG:Debug>:debug>$<$<CONFIG:Release>:release>")
set_target_properties(${TARGET_NAME} PROPERTIES
	VS_GLOBAL_SOURCE_GROUP "Source Files"
    VS_GLOBAL_HEADER_GROUP "Header Files"
	
    RUNTIME_OUTPUT_DIRECTORY "${_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${_OUTPUT_DIR}"
)

target_compile_options(${TARGET_NAME} PRIVATE
    /std:c++14
    /utf-8
    /W3
    /wd4100
    /wd4101
    /wd4996
    /permissive
	
    $<$<CXX_COMPILER_ID:MSVC>:/Zc:__cplusplus>
    $<$<CONFIG:Release>:/Od>
    $<$<CONFIG:Release>:/Zi>
    $<$<CONFIG:Debug>:/Od>
)

target_link_options(${TARGET_NAME} PRIVATE
    /OPT:NOREF
    /OPT:NOICF
    $<$<CONFIG:Release>:/DEBUG>
)

target_include_directories(${TARGET_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/libs
    ${CMAKE_SOURCE_DIR}/libs/ffmpeg/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../rimeplayer/include
)

target_link_directories(${TARGET_NAME} PRIVATE
    $<$<CONFIG:Debug>:${CMAKE_SOURCE_DIR}/libs/ffmpeg/lib/debug>
    $<$<CONFIG:Release>:${CMAKE_SOURCE_DIR}/libs/ffmpeg/lib>
)

target_link_libraries(${TARGET_NAME} PRIVATE
    User32
    Ole32
    OleAut32
    Shell32
    Uuid
    Advapi32
    Imm32
    Version
    Msimg32
    Ws2_32
    GDI32
    OPENGL32
	
    # FFmpeg
    swscale
    swresample
    avcodec
    avdevice
    avfilter
    avformat
    avutil
)