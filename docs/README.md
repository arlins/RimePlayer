# RimePlayer

[![License](https://img.shields.io/badge/license-LGPLv2.1%2B-blue.svg)](LICENSE)
[![Standard](https://img.shields.io/badge/C%2B%2B-14%20%7C%2017%20%7C%2020-b30047.svg)](https://en.cppreference.com/w/cpp/14)
[![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20iOS%20%7C%20MacOS%20%7C%20Android%20%7C%20HarmonyOS%20%7C%20Linux%20%7C%20Unix-lightgrey.svg)]()

`RimePlayer` is a high-performance, cross-platform multimedia player core built on [FFmpeg](https://ffmpeg.org) and written in **C++14**, supporting Windows, iOS, macOS, Android, Linux, and more. It uses [miniaudio](https://github.com/mackron/miniaudio) for audio playback and [SignalsmithStretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) for pitch-preserving time stretching.

## 🧩 Architecture

### 1. Threading Model

```text
┌───────────────────────────────────────────────────────────────────────────────────────────┐
│                                         UI Thread                                         │
└─────────────────────────────────────────────┬─────────────────────────────────────────────┘
                                              │ Post Command (Async)
                                              ▼
┌─────────────────────────────────────────────────────────────────────────────────────────────┐
│                                 Engine Control Thread                                       │
└──────────┬──────────────────────────┬───────────────────────────┬───────────────────────────┘
           │                          │                           │                         │
           ▼                          ▼                           ▼                         ▼
┌────────────────────┐     ┌────────────────────┐     ┌────────────────────┐     ┌────────────────────┐
│    AudioDecoder    │     │    VideoDecoder    │     │      Demuxer       │     │    VideoRender     │
│   (Audio Decode)   │     │   (Video Decode)   │     │      (Demux)       │     │   (Video Render)   │
└────────────────────┘     └────────────────────┘     └────────────────────┘     └────────────────────┘
```

### 2. Media Pipeline

Starting from demuxing, streams are dispatched to audio/video decoders, queue management, and A/V synchronization, before outputting to platform audio devices and UI/GPU rendering pipelines.

```text
                                 ┌────────────────────────┐
                                 │        Demuxer         │
                                 └───────────┬────────────┘
                                             │
                   ┌─────────────────────────┴─────────────────────────┐
                   │ Push Packet                                       │ Push Packet
                   ▼                                                   ▼
┌────────────────────────────────────┐              ┌────────────────────────────────────┐
│    AudioDecoder (Audio Thread)     │              │    VideoDecoder (Video Thread)     │
└──────────────────┬─────────────────┘              └──────────────────┬─────────────────┘
                   │ Push Frame (PCM Queue)                            │ Push Frame (Video Queue)
                   ▼                                                   ▼
┌────────────────────────────────────┐              ┌────────────────────────────────────┐
│           AudioRenderer            │              │   VideoRenderer (Render Thread)    │
│   - Reads PCM via miniaudio        │              │   - A/V sync control               │
│   - Maintains Master Audio Clock   │              │   - Frame pacing & queue mgmt      │
└──────────────────┬─────────────────┘              └──────────────────┬─────────────────┘
                   ▲                                                   │
                   │ Pull (Audio Callback)                             │ Notify Upper Layer
                   │                                                   │
                   │                Core Engine Layer                  │
==================================================================================================
                   │             Platform Adapter Layer                │
                   │                                                   │
                   │ PCM Data                                          │ Video Frame / HW Buffer
                   │                                                   ▼
┌────────────────────────────────────┐              ┌────────────────────────────────────┐
│ Audio Output (WASAPI/AudioUnit/AA) │              │ Video Render (CPU / GPU Rendering) │
└────────────────────────────────────┘              └────────────────────────────────────┘
```

## 3. Video Rendering Pipeline

Each platform supports both **Hardware Decoding (GPU texture / hardware buffer rendering)** and **Software Decoding (CPU memory frame rendering)**:

```text
Windows
  ├─ D3D11VA HW Decode ──> NV12 (GPU Texture)      ──> D3D11 Render ID3D11Texture2D
  └─ CPU SW Decode     ──> BGRA32 (System Memory)  ──> CPU Software / Texture Render

Apple (iOS / macOS)
  ├─ VideoToolbox HW Decode ──> CVPixelBufferRef   ──> Metal / OpenGL Texture Render
  └─ CPU SW Decode          ──> BGRA32             ──> Metal / CoreGraphics Render

Android
  ├─ MediaCodec HW Decode ──> AVMediaCodecBuffer   ──> release_buffer / OpenGL Render
  └─ CPU SW Decode        ──> RGBA32               ──> ANativeWindow / OpenGL Render
```

> See `examples/` for platform integrations (Windows, iOS, macOS, and Android, covering HW/SW decoding and CPU/GPU rendering). Other platforms like Linux can be easily adapted from these examples.

## 🎯 Key Features
* **Supports Any Stream**: Whatever FFmpeg supports, including local files/RTMP/HTTPS...
* **Playback Control**: Full lifecycle (`open`, `close`, `play`, `pause`)
* **Accurate Seeking**: Fast, frame-chasing seek
* **Buffering**: Network buffering state detection
* **Auto Reconnection**: Automatic recovery on connection drop
* **Playback Speed**: Smooth, pitch-preserving speed adjustment
* **Volume Control**: Independent audio volume adjustment
* **Media Info & Callbacks**: Duration, progress, first-frame, and completion events
* **Audio/Video Only**: Standalone audio-only or video-only playback
* **Memory Efficiency**: Built-in object pooling to reduce heap allocations
* **Hardware & Software Decoding**: Seamless switching between HW and SW decoders
* **GPU & CPU Rendering**: Flexible GPU texture (Zero-Copy) and CPU software rendering
* **Frame Download**: Copies hardware-decoded frames to CPU memory
* **Background Recovery**: Decoder reconstruction for mobile background context loss
* **Tight A/V Sync**: Audio-video synchronization within `10ms`
* **Low Latency**: Microsecond-level control responsiveness

## 📁 Directory Structure

* **`rimeplayer/`**: Core player source code
  * `include/`: Public header files
  * `src/foundation/`: Platform-agnostic utilities (threads, queues, object pools, clocks, etc.)
  * `src/core/`: Demuxing, A/V decoding, rendering, and synchronization implementation
  * `src/player/`: Public API wrappers
  * `src/3rdparty/`: Bundled third-party dependencies
* **`ffmpeg/`**: FFmpeg build scripts for supported platforms
* **`examples/`**: Sample applications (Windows / iOS / macOS / Android)
* **`docs/`**: Technical documentation

## 🛠️ Build Instructions

### Third-Party Dependencies

`RimePlayer` depends on three open-source libraries:

* [**FFmpeg**](https://ffmpeg.org) (`6.1.2`): Core demuxing and codec library
* [**miniaudio**](https://github.com/mackron/miniaudio): Cross-platform audio playback library
* [**SignalsmithStretch**](https://github.com/Signalsmith-Audio/signalsmith-stretch): Cross-platform C++ audio time-stretching library
* [**stb**](https://github.com/nothings/stb): Cross-platform C/C++ libraries (used for snapshot saving in examples only)

> **Note**: `miniaudio` and `SignalsmithStretch` are already bundled in the source tree. Only the **FFmpeg binaries** need to be built beforehand.

### Prerequisites

* **MSYS2** (required on Windows to run shell build scripts)
* **CMake** `3.15` or higher

### Windows

1. Run the build script to compile `ffmpeg-6.1.2`:

   ```bash
   ./ffmpeg/build_ffmpeg_win_msvc_x64.bat
   ```

2. Copy the generated binaries from `./ffmpeg/build` to `examples/win32/libs/ffmpeg` with the following structure:

   ```text
   examples/win32/libs/ffmpeg/
   ├── bin/*.dll
   ├── lib/*.lib
   └── include/
   ```

3. Run `examples/win32/make.bat` to generate the Visual Studio solution.

4. Open `examples/win32/build/player.sln` to build and debug.

### Android

> **Note**: The following steps cross-compile binaries on **Windows**.

1. Run the build script to compile `openssl-3.3.2` and `ffmpeg-6.1.2`:

   ```bash
   ./ffmpeg/build_openssl_android_arm64_static.bat
   ./ffmpeg/build_ffmpeg_android_arm64_shared.bat
   ```

2. Copy the generated binaries from `./ffmpeg/build` to `examples/android/player/app/src/main/cpp/jniLibs/ffmpeg/` with the following structure:

   ```text
   examples/android/player/app/src/main/cpp/jniLibs/ffmpeg/
   ├── include/
   └── lib/arm64-v8a/*.so
   ```

   > This script builds for `arm64-v8a` by default. Modify the script if other ABIs are needed.

3. Open `examples/android/player` in **Android Studio** to build and debug.

### iOS

1. Run the build script to compile `ffmpeg-6.1.2`:

   ```bash
   ./ffmpeg/build_ffmpeg_ios_arm64.sh
   ```

   > This script builds for `arm64` by default. Use `build_ffmpeg_ios_x86_64.sh` for the `x86_64` simulator.

2. Copy the generated binaries from `./ffmpeg/build` to `examples/ios/libs/ffmpeg` with the following structure:

   ```text
   examples/ios/libs/ffmpeg/
   ├── include/
   └── lib/*.a
   ```

3. Open `examples/ios/iosplayer.xcodeproj` in **Xcode** to build and debug.

### macOS

1. Run the build script to compile `ffmpeg-6.1.2`:

   ```bash
   ./ffmpeg/build_ffmpeg_macos_arm64.sh
   ```

   > This script builds for Apple Silicon (`arm64`) by default. Use `build_ffmpeg_macos_x86_64.sh` for Intel (`x86_64`).

2. Copy the generated binaries from `./ffmpeg/build` to `examples/mac/libs/ffmpeg` with the following structure:

   ```text
   examples/mac/libs/ffmpeg/
   ├── include/
   └── lib/*.a
   ```

3. Open `examples/mac/macplayer.xcodeproj` in **Xcode** to build and debug.

### Linux

Build the FFmpeg binaries manually, link the player core, and implement the platform adapter layer by referring to the other platform examples.

### HarmonyOS

No example is provided for this platform, but it should be straightforward to implement by referring to how it’s done on other platforms.

## 📜 License

This project is licensed under **[LGPLv2.1 or later](LICENSE)**. When using or distributing this software, please also comply with the licenses of its third-party dependencies:

* [**FFmpeg**](https://ffmpeg.org) (`6.1.2`)
* [**miniaudio**](https://github.com/mackron/miniaudio)
* [**SignalsmithStretch**](https://github.com/Signalsmith-Audio/signalsmith-stretch)
* [**stb**](https://github.com/nothings/stb)