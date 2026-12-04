@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

REM ====================================================================
REM OpenSSL 3.3.2 Windows -> Android (arm64-v8a) Static (.a) Build Script
REM ====================================================================

cd /d "%~dp0"
set "SCRIPT_DIR=%CD%"
echo Working directory: %SCRIPT_DIR%

REM 1. Configuration variables
set "OPENSSL_VERSION=3.3.2"
set "SRC_DIR=openssl-%OPENSSL_VERSION%"
set "TAR_BALL=%SRC_DIR%.tar.gz"
set "DOWNLOAD_URL=https://github.com/openssl/openssl/releases/download/openssl-%OPENSSL_VERSION%/%TAR_BALL%"
set "DOWNLOAD_DIR=%SCRIPT_DIR%\downloads"
set "TAR_PATH=%DOWNLOAD_DIR%\%TAR_BALL%"
set "INSTALL_DIR=%SCRIPT_DIR%\build\openssl-android-arm64-static"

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

REM 3. Validate NDK toolchain and MSYS2 build tools (perl & make)
set "HOST_TAG=windows-x86_64"
set "LLVM_BIN=%NDK_ROOT%\toolchains\llvm\prebuilt\%HOST_TAG%\bin"
set "CLANG_CMD=%LLVM_BIN%\aarch64-linux-android%ANDROID_API%-clang.cmd"

if not exist "%CLANG_CMD%" (
    echo [Error] NDK clang not found at: "%CLANG_CMD%"
    echo Please check NDK_ROOT and ANDROID_API.
    pause
    exit /b 1
)

"%MSYS2_BASH%" -lc "command -v perl >/dev/null 2>&1 && command -v make >/dev/null 2>&1"
if errorlevel 1 (
    echo [Error] 'perl' or 'make' not found in MSYS2.
    echo Please run in MSYS2: pacman -Syu make perl
    pause
    exit /b 1
)

echo === Step 1: Checking OpenSSL %OPENSSL_VERSION% archive ===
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
set "NDK_ROOT_POSIX=%NDK_ROOT:\=/%"

if exist "%SRC_DIR%" rmdir /s /q "%SRC_DIR%"
"%MSYS2_BASH%" -lc "cd '%SCRIPT_DIR_POSIX%' && tar --force-local -zxf 'downloads/%TAR_BALL%'"
if errorlevel 1 (
    echo [Error] Extraction failed.
    pause
    exit /b 1
)

echo === Step 3: Configuring, building, and installing Android arm64-v8a (.a) ===
set "MSYS2_PATH_TYPE=inherit"
set "PATH=%LLVM_BIN%;%MSYS2_ROOT%\usr\bin;%PATH%"

set "BUILD_SH=%SCRIPT_DIR%\build_openssl_arm64_step.sh"
(
    echo #!/bin/bash
    echo set -e
    echo cd "%SCRIPT_DIR_POSIX%/%SRC_DIR%"
    echo TOOLCHAIN="%LLVM_BIN_POSIX%"
    echo TARGET_TRIPLE="aarch64-linux-android%ANDROID_API%"
    echo export CC="$TOOLCHAIN/${TARGET_TRIPLE}-clang"
    echo export CXX="$TOOLCHAIN/${TARGET_TRIPLE}-clang++"
    echo export AR="$TOOLCHAIN/llvm-ar"
    echo export RANLIB="$TOOLCHAIN/llvm-ranlib"
    echo export LD="$TOOLCHAIN/ld.lld"
    echo perl ./Configure linux-aarch64 ^\
    echo   -D__ANDROID_API__=%ANDROID_API% ^\
    echo   -fPIC ^\
    echo   -Wl,-z,max-page-size=16384 ^\
    echo   no-shared ^\
    echo   no-tests ^\
    echo   no-docs ^\
    echo   --prefix="%INSTALL_DIR_POSIX%" ^\
    echo   --openssldir="%INSTALL_DIR_POSIX%/ssl"
    echo make -j$(nproc^)
    echo make install_sw
) > "%BUILD_SH%"

"%MSYS2_BASH%" -c "set -e; bash '%SCRIPT_DIR_POSIX%/build_openssl_arm64_step.sh'"
set "BUILD_ERR=%ERRORLEVEL%"
if exist "%BUILD_SH%" del /f /q "%BUILD_SH%"

if not "%BUILD_ERR%"=="0" (
    echo [Error] Android arm64-v8a OpenSSL build failed.
    pause
    exit /b 1
)

echo === Done! ===
echo Output directory: %INSTALL_DIR%
pause
endlocal