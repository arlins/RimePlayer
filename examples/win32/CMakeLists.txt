cmake_minimum_required(VERSION 3.15)
project(player)

if(MSVC)
    set(CMAKE_CONFIGURATION_TYPES "Release;Debug;MinSizeRel;RelWithDebInfo" CACHE STRING "" FORCE)
    set(CMAKE_VS_STARTUP_PROJECT app)
endif()

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

add_subdirectory(player)