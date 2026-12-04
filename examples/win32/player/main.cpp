#include "media_player.h"
#include "player_control_view.h"

namespace {

void updateControlViewVisibility(HWND ownerHwnd, PlayerControlView& controlView) {
    POINT pt{};
    if (!GetCursorPos(&pt) || !controlView.isOwnerActive()) {
        controlView.show(false);
        return;
    }

    HWND ctrlHwnd = controlView.getHWND();
    if (ctrlHwnd && IsWindow(ctrlHwnd)) {
        RECT ctrlRect{};
        if (GetWindowRect(ctrlHwnd, &ctrlRect) && PtInRect(&ctrlRect, pt)) {
            controlView.show(true);
            return;
        }
    }

    RECT ownerRect{};
    if (ownerHwnd && GetWindowRect(ownerHwnd, &ownerRect) && PtInRect(&ownerRect, pt)) {
        controlView.show(true);
        return;
    }

    controlView.show(false);
}

} // namespace

int WINAPI WinMain(HINSTANCE h, HINSTANCE, LPSTR cmds, int show) {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        gdiplusToken = 0;
    }

    const char* TEST_URLS1[] = {
        /*00*/"D:/videos/moon2.mp4",
        /*01*/"D:/videos/moon-10s.mp4",
        /*02*/"D:/videos/moon-10s-mono.mp4",
        /*03*/"D:/videos/moon-10s-noaudio.mp4",
        /*04*/"D:/videos/moon-10s-stereo.wav",
        /*05*/"D:/videos/moon-20s.mp4",
        /*06*/"D:/videos/moon-20s-noaudio.mp4",
        /*07*/"D:/videos/moon-30s.mp4",
        /*08*/"D:/videos/sync_test_1min.mp4", 
        /*09*/"D:/videos/4k-60fps.mp4", // 4K
        /*10*/"D:/videos/8k-30fps.mp4" // 8K
    };
    const char* TEST_URLS2[] = {
        /*00*/"rtmp://127.0.0.1:1935/live/test", // rtmp
        /*01*/"rtmp://liteavapp.qcloud.com/live/liteavdemoplayerstreamid",
        /*02*/"http://127.0.0.1/moon-20s.mp4", // mp4
        /*03*/"http://127.0.0.1/moon-20s-noaudio.mp4",
        /*04*/"https://vjs.zencdn.net/v/oceans.mp4",
        /*05*/"http://devimages.apple.com/iphone/samples/bipbop/gear3/prog_index.m3u8", // m3u8
        /*06*/"https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_adv_example_hevc/master.m3u8",
        /*07*/"https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_adv_example_hevc/v5/prog_index.m3u8",
    };

    std::string url = (TEST_URLS1[5]);

    // Create player
    auto* player = new MediaPlayer<DX11Window>(640, 426);
    //auto* player = new MediaPlayer<GdiWindow>(640, 426);

    // Setup opts
    RmPlaybackOptions opts;
    opts.setUrl(url.c_str());
    opts.setAutoPlay(true);
    //opts.setFormat("mp4");

    if (player->render_layer.isD3D11Renderer()) {
        opts.setDecoderType(RM_DECODE_TYPE_HARDWARE);
        opts.setFrameType(RM_FRAME_TYPE_GPU_Texture);
        opts.setD3D11DeviceLuid(player->render_layer.getD3D11DeviceLUID());
    } else {
        opts.setDecoderType(RM_DECODE_TYPE_SOFTWARE);
        opts.setFrameType(RM_FRAME_TYPE_CPU_BGRA32);
    }

    // Create control view
    PlayerControlView controlView;
    controlView.init(player->render_layer.getHWND(), h);

    controlView.onPlayPauseTapped = [player]() {
        player->playOrPause();
    };
    controlView.onSeekBackwardTapped = [player]() {
        player->core_player->seekToOffset(-5 * RM_TIME_BASE_US);
    };
    controlView.onSeekForwardTapped = [player]() {
        player->core_player->seekToOffset(5 * RM_TIME_BASE_US);
    };
    controlView.onSeekZeroTapped = [player]() {
        player->core_player->seek(0);
    };
    controlView.onSeekEndTapped = [player]() {
        player->core_player->seek(player->core_player->getDuration());
    };
    controlView.onOpenTapped = [player, opts]() {
        player->open(opts);
    };
    controlView.onCloseTapped = [player]() {
        player->close(false);
    };
    controlView.onReplayTapped = [player]() {
        player->replay();
    };
    controlView.onReopenTapped = [player]() {
        player->reopen(false);
    };
    controlView.onReloadTapped = [player]() {
        player->reload();
    };
    controlView.onSpeedTapped = [player]() {
        int currentSpeed = player->core_player->getSpeed();
        if (currentSpeed == 1000) player->core_player->setSpeed(2000);
        else if (currentSpeed == 2000) player->core_player->setSpeed(500);
        else player->core_player->setSpeed(1000);
    };
    controlView.onVolumeTapped = [player]() {
        int currentVol = player->core_player->getVolume();
        if (currentVol > 50) player->core_player->setVolume(50);
        else if (currentVol > 0) player->core_player->setVolume(0);
        else player->core_player->setVolume(100);
    };
    controlView.onSeekChanged = [player](double progress, bool isTracking) {
        if (!isTracking && player->core_player) {
            int64_t duration = player->core_player->getDuration();
            if (duration > 0) {
                int64_t pos = static_cast<int64_t>(duration * progress);
                player->core_player->seek(pos);
            }
        }
    };
    controlView.onDebugTapped = [player] {
        PLAYER_LOG("CorePlayerDebugInfo:\n%s\n", player->getDebugRuntimeInfo().c_str());
    };

    // Init key cmds
    player->render_layer.setEventWatcher([&player, &controlView, url, opts](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_DESTROY) {
            controlView.show(false);
            PostQuitMessage(0);
            return 0;
        }

        if (msg == WM_MOVE || msg == WM_SIZE) {
            controlView.syncToOwner(controlView.isVisible());
            return -1;
        }

        int64_t seek_step = 5 * RM_TIME_BASE_US;

        if (msg == WM_KEYDOWN) {
            if (wParam == VK_SPACE) {
                player->playOrPause();
            } else if (wParam == VK_LEFT) {
                player->core_player->seekToOffset(-seek_step);
            } else if (wParam == VK_RIGHT) {
                player->core_player->seekToOffset(seek_step);
            } else if (wParam == VK_UP) {
                player->core_player->seek(0);
            } else if (wParam == VK_DOWN) {
                player->core_player->seek(player->core_player->getDuration());
            } else if (wParam == VK_DECIMAL) {
                player->close(false);
            } else if (wParam == VK_NUMPAD0) {
                player->open(opts);
            } else if (wParam == VK_NUMPAD1) {
                player->core_player->setSpeed(500);
            } else if (wParam == VK_NUMPAD2) {
                player->core_player->setSpeed(1000);
            } else if (wParam == VK_NUMPAD3) {
                player->core_player->setSpeed(2000);
            } else if (wParam == VK_NUMPAD4) {
                player->core_player->setVolume(10);
            } else if (wParam == VK_NUMPAD5) {
                player->core_player->setVolume(50);
            } else if (wParam == VK_NUMPAD6) {
                player->core_player->setVolume(100);
            } else if (wParam == VK_NUMPAD7) {
                player->replay(); // Seek(0) + play
            } else if (wParam == VK_NUMPAD8) {
                player->replay(); // Close + open
            } else if (wParam == VK_NUMPAD9) {
                player->reload(); // Close + open + keep pos
            } else if (wParam == 'Q') {
                PLAYER_LOG("CorePlayerDebugInfo:\n%s\n", player->getDebugRuntimeInfo().c_str());
            } else if (wParam == 'W') {
                player->takeVideoSnapshot("D:/snapshot.png");
            } else if (wParam == 'A') {
                if (player->core_player->isSuspended()) {
                    player->resume();
                    player->rebuildVideoDecoder();
                } else {
                    player->suspend();
                }
            }
        }

        return -1;
    });

    // Open stream
    player->open(opts);

    // Event loop
    MSG msg = {};
    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        updateControlViewVisibility(player->render_layer.getHWND(), controlView);

        if (player->core_player && player->core_player->getDuration() > 0 && controlView.isVisible()) {
            double progress = static_cast<double>(player->core_player->getCurrentPlaybackTime())
                / static_cast<double>(player->core_player->getDuration());
            controlView.setProgressValue(progress);
        }
        controlView.showDebugInfo(player->getDebugFrameInfo());

        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // Quit
    controlView.destroy();
    player->close(true);
    delete player;

    if (gdiplusToken != 0) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        gdiplusToken = 0;
    }

    return 0;
}