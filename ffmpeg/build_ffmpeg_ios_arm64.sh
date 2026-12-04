#!/bin/bash
# brew install nasm yasm pkg-config
# chmod +x build_ffmpeg_ios_arm64.sh
# sudo xcode-select --switch /Applications/Xcode.app/Contents/Developer
# xcrun --sdk iphoneos --show-sdk-path

# ==========================================
# FFmpeg 6.1.2 iOS Device (arm64) Build Script
# ==========================================

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
cd "$SCRIPT_DIR"
echo $(pwd)

# Set configuration variables
FFMPEG_VERSION="6.1.2"
SRC_DIR="ffmpeg-${FFMPEG_VERSION}"
TAR_BALL="${SRC_DIR}.tar.bz2"
DOWNLOAD_URL="https://ffmpeg.org/releases/${TAR_BALL}"
DOWNLOAD_DIR="$(pwd)/downloads"
TAR_PATH="${DOWNLOAD_DIR}/${TAR_BALL}"
INSTALL_DIR="$(pwd)/build/ffmpeg-ios-arm64"

MIN_IOS_VERSION="12.0"
DEVICE_SDK_PATH=$(xcrun --sdk iphoneos --show-sdk-path)

echo "=== Step 1: Checking / Downloading FFmpeg ${FFMPEG_VERSION} source code ==="
mkdir -p "${DOWNLOAD_DIR}"

if [ -f "${TAR_PATH}" ]; then
    echo "Found existing archive at ${TAR_PATH}, skipping download."
else
    echo "Archive not found. Downloading to ${TAR_PATH}..."
    curl -L "${DOWNLOAD_URL}" -o "${TAR_PATH}"
    if [ $? -ne 0 ]; then
        echo "Error: Download failed! Please check your network connection."
        rm -f "${TAR_PATH}"
        exit 1
    fi
fi

echo "=== Step 2: Extracting source code ==="
rm -rf "${SRC_DIR}"
tar -jxf "${TAR_PATH}"

echo "=== Step 3: Configuring build options for iPhone (arm64) ==="
cd "${SRC_DIR}" || exit

export CFLAGS="-arch arm64 -miphoneos-version-min=${MIN_IOS_VERSION} -isysroot ${DEVICE_SDK_PATH}"
export LDFLAGS="-arch arm64 -miphoneos-version-min=${MIN_IOS_VERSION} -isysroot ${DEVICE_SDK_PATH}"

# Configure
./configure \
    --prefix="${INSTALL_DIR}" \
    --enable-static \
    --disable-shared \
    --enable-gpl \
    --enable-nonfree \
    --disable-doc \
    --disable-programs \
    --disable-avdevice \
    --disable-avfilter \
    --disable-postproc \
    --enable-pic \
    --enable-securetransport \
    --enable-cross-compile \
    --target-os=darwin \
    --arch=arm64 \
    --cc="clang -arch arm64 -isysroot ${DEVICE_SDK_PATH}" \
    --cxx="clang++ -arch arm64 -isysroot ${DEVICE_SDK_PATH}"

if [ $? -ne 0 ]; then
    echo "Error: Configure failed!"
    exit 1
fi

echo "=== Step 4: Compiling binaries (Using all CPU cores) ==="
make -j$(sysctl -n hw.ncpu)

if [ $? -ne 0 ]; then
    echo "Error: Compilation failed!"
    exit 1
fi

echo "=== Step 5: Installing to output directory ==="
make install

echo "Success: FFmpeg iOS Device (arm64) built successfully!"
echo "Output files are located at: ${INSTALL_DIR}"