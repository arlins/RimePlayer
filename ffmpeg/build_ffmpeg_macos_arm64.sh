#!/bin/bash
# brew install nasm yasm pkg-config
# chmod +x build_ffmpeg_macos.sh
# sudo xcode-select --switch /Library/Developer/CommandLineTools

# ==========================================
# FFmpeg 6.1.2 macOS Local Build Script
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
INSTALL_DIR="$(pwd)/build/ffmpeg-macos-arm64"

MIN_MACOS_VERSION="12.0"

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

echo "=== Step 3: Configuring build options ==="
cd "${SRC_DIR}" || exit

export CFLAGS="-arch arm64 -mmacosx-version-min=${MIN_MACOS_VERSION}"
export LDFLAGS="-arch arm64 -mmacosx-version-min=${MIN_MACOS_VERSION}"

# Configure static libraries for macOS
./configure \
    --prefix="${INSTALL_DIR}" \
    --enable-static \
    --disable-shared \
    --enable-gpl \
    --enable-nonfree \
    --disable-doc \
    --disable-programs \
    --enable-pic \
    --enable-securetransport \
    --enable-cross-compile \
    --arch=aarch64 \
    --target-os=darwin \
    --cc="clang -arch arm64" \
    --cxx="clang++ -arch arm64"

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

echo "Success: FFmpeg built successfully"
echo "Output files are located at: ${INSTALL_DIR}"