/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file defines common cross-platform macros.
 *******************************************************************/

#pragma once

// ===============================
// DEBUG
// ===============================

#if !defined(NDEBUG) || defined(_DEBUG) || defined(DEBUG)
#define RM_DEBUG 1
#endif


// ===============================
// CXX
// ===============================

#define RM_CXX __cplusplus

#define RM_CXX20 202002L
#define RM_CXX17 201703L
#define RM_CXX14 201402L
#define RM_CXX11 201103L
#define RM_CXX98 199711L


// ==================================
// OS
// ==================================

// Windows
#if defined(_WIN32) || defined(__WIN32__) || defined(_WIN64) 
#define RM_OS_WIN 1 // Win32
#if defined(WINAPI_FAMILY) && (WINAPI_FAMILY != 100 /*WINAPI_FAMILY_DESKTOP_APP*/)
#define RM_OS_WINRT 1 // WinRT
#endif
// Apple: iOS / macOS / WatchOS / tvOS
#elif defined(__APPLE__) 

#include <TargetConditionals.h> // For TARGET_OS_X
#define RM_OS_DARWIN 1 // Apple

#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#define RM_OS_iOS 1 // iOS
#if TARGET_OS_SIMULATOR
    #define RM_OS_iOS_SIMULATOR 1
#else
    #define RM_OS_iOS_DEVICE 1
#endif
#elif defined(TARGET_OS_WATCH) && TARGET_OS_WATCH
#define RM_OS_WATCHOS 1 // WatchOS
#elif defined(TARGET_OS_TV) && TARGET_OS_TV
#define RM_OS_TVOS 1 // tvOS
#elif defined(TARGET_OS_OSX) && TARGET_OS_OSX
#define RM_OS_MACOS 1 // macOS
#endif

#if defined(TARGET_OS_MAC) && TARGET_OS_MAC
#define RM_OS_DARWIN_NATIVE
#endif

// HarmonyOS / OpenHarmony
#elif defined(__OHOS__) || defined(__OpenHarmony__) 
#define RM_OS_OHOS 1
// Android
#elif defined(__ANDROID__) || defined(ANDROID) 
#define RM_OS_ANDROID 1 // Android
#define RM_OS_LINUX 1 // Linux
// Linux
#elif defined(__linux__) || defined(__linux) 
#define RM_OS_LINUX 1 // Linux
// Unix-like
#elif defined(__FreeBSD__) || defined(__DragonFly__) || defined(__FreeBSD_kernel__)
#define RM_OS_FREEBSD 1
#define RM_OS_BSD 1
#elif defined(__QNXNTO__)
#define RM_OS_QNX 1
#elif defined(__HAIKU__)
#define RM_OS_HAIKU 1
#endif

// UNIX / POSIX
#if !defined(RM_OS_WIN)
#define RM_OS_UNIX 1
#include <unistd.h> // For _POSIX_VERSION
#if defined(_POSIX_VERSION)
#define RM_OS_POSIX 1
#endif
#endif


// ==================================
// 32-64 bits
// ==================================

#if defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__) || defined(__LP64__)
#define RM_BIT_64 1
#elif defined(_M_IX86) || defined(__i386__) || defined(__arm__)
#define RM_BIT_32 1
#endif

// ==================================
// Arch
// ==================================

// x86
#if defined(_M_IX86) || defined(__i386__)
#define RM_ARCH_X86 1
#define RM_ARCH_X86_32 1
#elif defined(_M_X64) || defined(__x86_64__)
#define RM_ARCH_X86 1
#define RM_ARCH_X86_64 1
#endif

// ARM
#if defined(_M_ARM) || defined(__arm__)
#define RM_ARCH_ARM 1
#define RM_ARCH_ARM_32 1
#elif defined(_M_ARM64) || defined(__aarch64__)
#define RM_ARCH_ARM 1 //  Apple Silicon (ARM64)
#define RM_ARCH_ARM_64 1
#endif

// MIPS
#if defined(__mips__)
#define RM_ARCH_MIPS 1
#endif

// PowerPC
#if defined(__powerpc__) || defined(__ppc__)
#define RM_ARCH_PPC 1
#endif

// RISC-V
#if defined(__riscv)
#define RM_ARCH_RISCV 1
#endif

// ======================================
// Compiler
// ======================================

#if defined(_MSC_VER)
#define RM_COMPILER_MSVC 1
#define RM_COMPILER_VER _MSC_VER
#elif defined(__clang__)
#define RM_COMPILER_CLANG 1
#define RM_COMPILER_VER (__clang_major__ * 100 + __clang_minor__)
#elif defined(__GNUC__)
#define RM_COMPILER_GCC 1
#define RM_COMPILER_VER (__GNUC__ * 100 + __GNUC_MINOR__)
#elif defined(__MINGW32__)
#define RM_COMPILER_MINGW
#define RM_COMPILER_VER (__GNUC__ * 100 + __GNUC_MINOR__)  
#elif defined(__INTEL_COMPILER)
#define RM_COMPILER_INTEL 1
#define RM_COMPILER_VER __INTEL_COMPILER
#endif

// ======================================
// Disable warning
// ======================================

#define RM_MAKESTR(s) #s
#define RM_JOINSTR(x,y) RM_MAKESTR(x ## y)
#define RM_DOPRAGMA(x) _Pragma(#x)

#if defined(RM_COMPILER_GCC) // GCC
#define RM_DISABLE_WARNING_PUSH                RM_DOPRAGMA(GCC diagnostic push)
#define RM_DISABLE_WARNING_POP                  RM_DOPRAGMA(GCC diagnostic pop)
#define RM_DISABLE_WARNING(warningName)   RM_DOPRAGMA(GCC diagnostic ignored warningName)

#elif defined(RM_COMPILER_CLANG) // Clang
#define RM_DISABLE_WARNING_PUSH                RM_DOPRAGMA(clang diagnostic push)
#define RM_DISABLE_WARNING_POP                  RM_DOPRAGMA(clang diagnostic pop)
#define RM_DISABLE_WARNING(warningName)   RM_DOPRAGMA(clang diagnostic ignored warningName)

#elif defined(RM_COMPILER_MSVC) // MSVC
#define RM_DISABLE_WARNING_PUSH                 __pragma(warning(push))
#define RM_DISABLE_WARNING_POP                   __pragma(warning(pop))
#define RM_DISABLE_WARNING(warningNum)      __pragma(warning(disable: warningNum))
#else
#define RM_DISABLE_WARNING_PUSH          
#define RM_DISABLE_WARNING_POP            
#define RM_DISABLE_WARNING(warning)       
#endif


// ==================================
// Common Tools
// ==================================

// RM_UNUSED
#define RM_UNUSED(x) (void)x

// The object accompanies the entire application lifecycle 
// and does not need to be released, thus avoiding the problem of uncontrollable 
// timing of static variable destruction when the program exits.
#define RM_LEAKY_SINGLETON_DEFINE(obj) do{ }while(0);

// RM_ASSERT
#ifdef RM_DEBUG
#include <assert.h>
#define RM_ASSERT(x) assert(x)
#define RM_ASSERT_M(cond, msg) \
do { \
    if (!(cond)) { \
        assert(false && msg); \
    } \
} while (false)
#else 
#define RM_ASSERT(x) do {} while (false);
#define RM_ASSERT_M(cond, msg) do {} while (false);
#endif // RM_DEBUG

#define RM_STATIC_ASSERT(cond) static_assert(bool(cond), #cond);
#define RM_STATIC_ASSERT_M(cond, msg) static_assert(bool(cond), msg);

// RM_SAFE_DELETE
#define RM_SAFE_DELETE(ptr) \
if (ptr !=  nullptr) { \
    delete ptr; \
    ptr = nullptr; \
}

// RM_PRETTY_FUNC: Pretty function name
#if defined(RM_COMPILER_GCC) || defined(RM_COMPILER_CLANG)
#define RM_PRETTY_FUNC __PRETTY_FUNCTION__
#elif defined(RM_COMPILER_MSVC)
#define RM_PRETTY_FUNC __FUNCSIG__
#else
#define RM_PRETTY_FUNC __func__  
#endif

// RM_DISABLE_COPY MOVE
#define RM_DISABLE_COPY(Class) \
    Class(const Class &) = delete;\
    Class &operator=(const Class &) = delete;

#define RM_DISABLE_MOVE(Class) \
    Class(Class &&) = delete; \
    Class &operator=(Class &&) = delete;

// ======================================
// Frameworks
// ======================================

// GLIB
#if !defined(RM_HAS_GLIB)
#if defined(__G_LIB_H__) || defined(GLIB_MAJOR_VERSION)
#define RM_HAS_GLIB 1
#endif
#endif

// GTK
#if !defined(RM_HAS_GTK)
#if defined(__GTK_H__) || defined(GTK_MAJOR_VERSION)
#define RM_HAS_GTK 1
#endif
#endif

// Qt
#ifdef QT_VERSION
#define RM_HAS_QT 1
#define RM_QT_VERSION QT_VERSION
#define RM_QT_MAJOR_VERSION ((QT_VERSION >> 16) & 0xFF)
#define RM_QT_MINOR_VERSION ((QT_VERSION >> 8) & 0xFF)
#define RM_QT_PATCH_VERSION (QT_VERSION & 0xFF)
#define RM_QT_VERSION_CHECK QT_VERSION_CHECK // QT_VERSION >= QT_VERSION_CHECK(5, 12, 0)) Qt 5.12+
#endif

// RM_HAS_OBJC
#ifdef RM_OS_DARWIN
#if defined(__has_feature)
    #if __has_feature(blocks)
    #define RM_HAS_OBJC 1
    #endif
#elif defined(__OBJC__)
    #define RM_HAS_OBJC 1
#endif
#endif // RM_OS_DARWIN

// ==================================
// CPU Instructions
// ==================================

// RM_PAUSE_ASM
// RM_PAUSE_ASM is used to pause the CPU for dozens or hundreds 
// of CPU cycles of decoding instructions.
#if defined(RM_ARCH_X86)
#if defined(RM_COMPILER_MSVC)
#include <intrin.h>
#define RM_PAUSE_ASM() _mm_pause()
#else
#define RM_PAUSE_ASM() __builtin_ia32_pause()
#endif
#elif defined(RM_ARCH_ARM)
#if defined(RM_COMPILER_MSVC)
#define RM_PAUSE_ASM() __yield()
#else
#define RM_PAUSE_ASM() __asm__ __volatile__("yield")
#endif
#else
#define RM_PAUSE_ASM() ((void)0)
#endif

// ======================================
// Export/Import
// ======================================
#if defined(RM_OS_WIN)
#define RM_DECL_EXPORT __declspec(dllexport)
#define RM_DECL_IMPORT __declspec(dllimport)
#define RM_DECL_HIDDEN
#elif defined(RM_COMPILER_GCC) || defined(RM_COMPILER_CLANG)
#define RM_DECL_EXPORT __attribute__((visibility("default")))
#define RM_DECL_IMPORT __attribute__((visibility("default")))
#define RM_DECL_HIDDEN __attribute__((visibility("hidden")))
#else
#define RM_DECL_EXPORT
#define RM_DECL_IMPORT
#define RM_DECL_HIDDEN
#endif

// ==================================
// Namespace
// ==================================
#define NAMESPACE_RIME rime
#define NAMESPACE_RIME_BEGIN namespace NAMESPACE_RIME {
#define NAMESPACE_RIME_END }

// ======================================
// RM_API & RM_LOCAL
// Static library: No configuration required
// Dynamic library: 
// Use "#define RM_DYNAMIC_LIB" to build for a dynamic library.
// Use "#define RM_EXPORT" to export APIs
// ======================================

#if defined(RM_DYNAMIC_LIB)
#if defined(RM_EXPORT)
#define RM_API RM_DECL_EXPORT
#define RM_LOCAL RM_DECL_HIDDEN
#else
#define RM_API RM_DECL_IMPORT
#define RM_LOCAL RM_DECL_HIDDEN
#endif
#else
#define RM_API
#define RM_LOCAL
#endif
