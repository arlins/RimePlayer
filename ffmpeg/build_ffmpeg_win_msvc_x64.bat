:: 1. Install MSYS2 with default dir
::		- MSYS2 UCRT64:pacman -Syu
::		- MSYS2 UCRT64:pacman -S --needed make tar diffutils mingw-w64-x86_64-nasm mingw-w64-x86_64-pkg-config

@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

REM ==========================================
REM FFmpeg 6.1.2 Windows (MSVC x64) Shared Build Script (.dll + .lib)
REM ==========================================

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
set "INSTALL_DIR=%SCRIPT_DIR%\build\ffmpeg-win-msvc-x64-shared"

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

REM 3. Locate Visual Studio vcvars64.bat
set "VCVARS64="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" (
            set "VCVARS64=%%i\VC\Auxiliary\Build\vcvars64.bat"
        )
    )
)

if not defined VCVARS64 (
    echo [Error] vcvars64.bat not found. Please install Visual Studio C++ workload.
    pause
    exit /b 1
)

echo === Step 1: Checking / Downloading FFmpeg %FFMPEG_VERSION% source ===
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

if exist "%SRC_DIR%" rmdir /s /q "%SRC_DIR%"
"%MSYS2_BASH%" -lc "cd '%SCRIPT_DIR_POSIX%' && tar --force-local -jxf 'downloads/%TAR_BALL%'"
if errorlevel 1 (
    echo [Error] Extraction failed.
    pause
    exit /b 1
)

echo === Step 3: Initializing MSVC x64 environment ===
call "%VCVARS64%"
if errorlevel 1 (
    echo [Error] Failed to load vcvars64.bat.
    pause
    exit /b 1
)

REM Append MSYS2 tools after MSVC paths so cl.exe and link.exe take priority
set "MSYS2_PATH_TYPE=inherit"
set "PATH=%PATH%;%MSYS2_ROOT%\mingw64\bin;%MSYS2_ROOT%\usr\bin"

echo === Step 4: Configuring, building, and installing ===
set "BUILD_SH=%SCRIPT_DIR%\build_step.sh"
(
    echo #!/bin/bash
    echo set -e
    echo cd "%SCRIPT_DIR_POSIX%/%SRC_DIR%"
    echo ./configure ^\
    echo   --prefix="%INSTALL_DIR_POSIX%" ^\
    echo   --toolchain=msvc ^\
    echo   --target-os=win64 ^\
    echo   --arch=x86_64 ^\
    echo   --disable-static ^\
    echo   --enable-shared ^\
    echo   --enable-gpl ^\
    echo   --enable-nonfree ^\
    echo   --disable-doc ^\
    echo   --disable-programs
    echo make -j$(nproc^)
    echo make install
) > "%BUILD_SH%"

"%MSYS2_BASH%" "%SCRIPT_DIR_POSIX%/build_step.sh"
set "BUILD_ERR=%ERRORLEVEL%"
if exist "%BUILD_SH%" del /f /q "%BUILD_SH%"

if not "%BUILD_ERR%"=="0" (
    echo [Error] FFmpeg build failed.
    pause
    exit /b 1
)

echo === Done! ===
echo Output directory: %INSTALL_DIR%
pause
endlocal