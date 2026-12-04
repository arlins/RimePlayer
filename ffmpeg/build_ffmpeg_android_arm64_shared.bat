@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

REM ====================================================================
REM FFmpeg 6.1.2 Windows -> Android (arm64-v8a) Shared (.so) Build Script
REM ====================================================================

cd /d "%~dp0"
set "SCRIPT_DIR=%CD%"
echo Working directory: %SCRIPT_DIR%

REM 1. Configuration variables
set "FFMPEG_VERSION=6.1.2"
set "SRC_DIR=ffmpeg-%FFMPEG_VERSION%"
set "TAR_BALL=%SRC_DIR%.tar.bz2"
set "DOWNLOAD_URL=https://ffmpeg.org/releases/%TAR_BALL%"
set "DOWNLOAD_DIR=%SCRIPT_DIR%\downloads"
set "TAR_PATH=%DOWNLOAD_DIR%\%TAR_BALL%"
set "INSTALL_DIR=%SCRIPT_DIR%\build\ffmpeg-android-arm64-v8a-shared"

REM OpenSSL static build output directory (adjust if you changed its path)
set "OPENSSL_INSTALL_DIR=%SCRIPT_DIR%\build\openssl-android-arm64-static"

set "ANDROID_API=21"
set "NDK_ROOT=D:\ProgramData\Android\Sdk\ndk\28.2.13676358"

REM 2. Locate MSYS2
set "MSYS2_ROOT="
if exist "C:\msys64\usr\bin\bash.exe" set "MSYS2_ROOT=C:\msys64"
if not defined MSYS2_ROOT if exist "D:\msys64\usr\bin\bash.exe" set "MSYS2_ROOT=D:\msys64"
if not defined MSYS2_ROOT if exist "C:\tools\msys64\usr\bin\bash.exe" set "MSYS2_ROOT=C:\tools\msys64"

if not defined MSYS2_ROOT (
    echo [Error] MSYS2 not found. Please install MSYS2 first.
    pause
    exit /b 1
)
set "MSYS2_BASH=%MSYS2_ROOT%\usr\bin\bash.exe"

REM 3. Validate NDK toolchain and OpenSSL static libraries
set "HOST_TAG=windows-x86_64"
set "LLVM_BIN=%NDK_ROOT%\toolchains\llvm\prebuilt\%HOST_TAG%\bin"
set "CLANG_CMD=%LLVM_BIN%\aarch64-linux-android%ANDROID_API%-clang.cmd"

if not exist "%CLANG_CMD%" (
    echo [Error] NDK clang not found at: "%CLANG_CMD%"
    echo Please check NDK_ROOT and ANDROID_API.
    pause
    exit /b 1
)

if not exist "%OPENSSL_INSTALL_DIR%\lib\libcrypto.a" (
    echo [Error] OpenSSL libcrypto.a not found at: "%OPENSSL_INSTALL_DIR%\lib\libcrypto.a"
    echo Please build OpenSSL for Android arm64-v8a first or check OPENSSL_INSTALL_DIR.
    pause
    exit /b 1
)

if not exist "%OPENSSL_INSTALL_DIR%\lib\libssl.a" (
    echo [Error] OpenSSL libssl.a not found at: "%OPENSSL_INSTALL_DIR%\lib\libssl.a"
    echo Please build OpenSSL for Android arm64-v8a first or check OPENSSL_INSTALL_DIR.
    pause
    exit /b 1
)

echo === Step 1: Checking FFmpeg %FFMPEG_VERSION% archive ===
if not exist "%DOWNLOAD_DIR%" mkdir "%DOWNLOAD_DIR%"

if exist "%TAR_PATH%" (
    echo Found existing archive at %TAR_PATH%, skipping download.
) else (
    echo Downloading from %DOWNLOAD_URL% ...
    curl -fL "%DOWNLOAD_URL%" -o "%TAR_PATH%"
    if errorlevel 1 (
        echo [Error] Download failed.
        if exist "%TAR_PATH%" del /f /q "%TAR_PATH%"
        pause
        exit /b 1
    )
)

echo === Step 2: Extracting source code ===
set "SCRIPT_DIR_POSIX=%SCRIPT_DIR:\=/%"
set "INSTALL_DIR_POSIX=%INSTALL_DIR:\=/%"
set "LLVM_BIN_POSIX=%LLVM_BIN:\=/%"
set "OPENSSL_POSIX=%OPENSSL_INSTALL_DIR:\=/%"

if exist "%SRC_DIR%" rmdir /s /q "%SRC_DIR%"
"%MSYS2_BASH%" -lc "cd '%SCRIPT_DIR_POSIX%' && tar --force-local -jxf 'downloads/%TAR_BALL%'"
if errorlevel 1 (
    echo [Error] Extraction failed.
    pause
    exit /b 1
)

echo === Step 3: Configuring, building, and installing Android arm64-v8a (.so) ===
set "MSYS2_PATH_TYPE=inherit"
set "PATH=%LLVM_BIN%;%MSYS2_ROOT%\usr\bin;%PATH%"

set "BUILD_SH=%SCRIPT_DIR%\build_android_arm64_step.sh"
(
    echo #!/bin/bash
    echo set -e
    echo cd "%SCRIPT_DIR_POSIX%/%SRC_DIR%"
    echo TOOLCHAIN="%LLVM_BIN_POSIX%"
    echo TARGET_TRIPLE="aarch64-linux-android%ANDROID_API%"
    echo CC="$TOOLCHAIN/${TARGET_TRIPLE}-clang"
    echo CXX="$TOOLCHAIN/${TARGET_TRIPLE}-clang++"
    echo AR="$TOOLCHAIN/llvm-ar"
    echo RANLIB="$TOOLCHAIN/llvm-ranlib"
    echo NM="$TOOLCHAIN/llvm-nm"
    echo STRIP="$TOOLCHAIN/llvm-strip"
    echo ./configure ^\
    echo   --prefix="%INSTALL_DIR_POSIX%" ^\
    echo   --enable-cross-compile ^\
    echo   --target-os=android ^\
    echo   --arch=aarch64 ^\
    echo   --cc="$CC" ^\
    echo   --cxx="$CXX" ^\
    echo   --ar="$AR" ^\
    echo   --ranlib="$RANLIB" ^\
    echo   --nm="$NM" ^\
    echo   --strip="$STRIP" ^\
    echo   --enable-shared ^\
    echo   --disable-static ^\
    echo   --enable-jni ^\
    echo   --enable-mediacodec ^\
    echo   --enable-decoder=h264_mediacodec ^\
    echo   --enable-decoder=hevc_mediacodec ^\
    echo   --enable-decoder=vp8_mediacodec ^\
    echo   --enable-decoder=vp9_mediacodec ^\
    echo   --enable-decoder=av1_mediacodec ^\
    echo   --enable-openssl ^\
    echo   --enable-gpl ^\
    echo   --enable-nonfree ^\
    echo   --disable-doc ^\
    echo   --disable-programs ^\
    echo   --disable-avdevice ^\
    echo   --extra-cflags="-O3 -fPIC -I%OPENSSL_POSIX%/include" ^\
    echo   --extra-ldflags="-Wl,-z,max-page-size=16384 -L%OPENSSL_POSIX%/lib"
    echo make -j$(nproc^)
    echo make install
) > "%BUILD_SH%"

"%MSYS2_BASH%" -c "set -e; bash '%SCRIPT_DIR_POSIX%/build_android_arm64_step.sh'"
set "BUILD_ERR=%ERRORLEVEL%"
if exist "%BUILD_SH%" del /f /q "%BUILD_SH%"

if not "%BUILD_ERR%"=="0" (
    echo [Error] Android arm64-v8a build failed. Check %SCRIPT_DIR%\%SRC_DIR%\ffbuild\config.log
    pause
    exit /b 1
)

echo === Done! ===
echo Output directory: %INSTALL_DIR%
pause
endlocal