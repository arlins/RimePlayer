#pragma once
#include <iostream>
#include <cstdio>
#include <mutex>
#include "dx11window.h"
#include "dx11window2.h"
#include "gdiwindow.h"
#include "rimeplayer/rm_player.h"
#include "stb/std_utils.h"
#include "coperation_queue.h"

using namespace NAMESPACE_RIME;

// MediaPlayer
template <typename RenderLayerType>
struct MediaPlayer : public RmPlaybackObserver {
    RenderLayerType render_layer;
    RmPlayer* core_player = nullptr;
    RmPlaybackOptions opts;

    RmVideoFrame last_video_frame;
    int64_t open_time = 0;
    int buffering_percent = 0;
    bool first_frame_arrived = false;

public:
    MediaPlayer(int w, int h) {
        static std::once_flag once_flag;
        std::call_once(once_flag, [] {
            cop::OperationMainQueue::startup();
        });

        render_layer.init("MediaPlayer", w, h);
    }

    std::string getUrl() {
        std::string s;
        s.resize(1024);
        opts.getUrl(const_cast<char*>(s.data()), s.size());

        return s;
    }

    std::string getWinTitle() {
        std::string title = render_layer.winName();
        title += std::string(", Decode = ") + decoderTypeString(opts.getDecoderType());
        title += std::string(", Output = ") + frameTypeString(opts.getFrameType());
        title += std::string(", URL = ") + getUrl();
        return title;
    }

    void open(const RmPlaybackOptions& _opts) {
        if (core_player == nullptr) {
            core_player = new RmPlayer();
            core_player->addObserver(this);
        }


        opts = _opts;
        open_time = now_time_ms();
        buffering_percent = 0;
        render_layer.setWinTitle(getWinTitle().c_str());

        core_player->setSpeed(1000);
        core_player->setVolume(100);
        core_player->open(opts);
    }

    void close(bool destroy_player) {
        if (core_player == nullptr) {
            return;
        }

        auto start_time = now_time_us();
        core_player->close();

        if (destroy_player) {
            render_layer.playerDidClosed();
            core_player->removeObserver(this);
            delete core_player;
            core_player = nullptr;
        }
        
        PLAYER_LOG("==== Close player, destroy = %d, cost = %lld us\n", destroy_player, now_time_us() - start_time);
    }

    void reopen(bool destroy) {
        RmPlaybackOptions new_opts = opts;
        new_opts.setSeekPos(0);

        close(destroy);
        open(new_opts);
    }

    void replay() {
        if (core_player == nullptr) {
            return;
        }

        core_player->seek(0);
        core_player->play();
    }

    void reload() {
        if (core_player == nullptr) {
            return;
        }

        int64_t pos = core_player->getCurrentPlaybackTime();
        RmPlaybackOptions new_opts = opts;
        new_opts.setSeekPos(pos);
        
        close(false);
        open(new_opts);
    }
    
    void rebuildVideoDecoder() {
        if (core_player) {
            core_player->rebuildVideoDecoder();
        }
    }

    void playOrPause() {
        if (core_player == nullptr) {
            return;
        }

        if (core_player->isPlaying()) {
            core_player->pause();
        } else {
            core_player->play();
        }
    }

    void suspend() {
        if (core_player) {
            core_player->suspend();
        }
    }

    void resume() {
        if (core_player) {
            core_player->resume();
        }
    }
    
    std::string getDebugRuntimeInfo() {
        if (core_player == nullptr) {
            return "Invalid core player";
        }

        std::string str;
        str.resize(1024 * 1024);
        core_player->getDebugRuntimeInfo(const_cast<char*>(str.data()), str.size());

        return str;
    }

    void takeVideoSnapshot(const std::string& file_path) {
        if (last_video_frame.empty()) {
            return;
        }

        auto q = cop::OperationQueue::createShared(1);
        q->addOperation([file_path, video_frame = last_video_frame] {
            RmVideoFrame cpu_frame;
            bool is_hw = video_frame.is_hw_frame();
            int64_t now = now_time_ms();

            if (is_hw) {
                bool success = transferHwFrameToCpu(video_frame, cpu_frame);
                PLAYER_LOG("==== transferHwFrameToCpu done, success = %d, cost = %lld ms\n",
                    success, now_time_ms() - now);
            } else {
                cpu_frame = video_frame;
            }

            bool saved = stb_utils::saveVideoFrameToFile(cpu_frame, file_path);
            PLAYER_LOG("==== takeVideoSnapshot done, cost = %lld ms, is_hw = %d saved = %d, file_path = %s\n",
                now_time_ms() - now, is_hw, saved, file_path.c_str());
        });

        q->setAutoDestroyedAfterAllOpsDone(true);
    }

    std::string getDebugFrameInfo() {
        if (core_player == nullptr) {
            return "Invalid core player";
        }

        std::string info = format_str("fpts = %.3f, current = %.3f, duration = %.3f, buffering = %d%%, size = %dx%d",
            us2sec(last_video_frame.pts()), us2sec(core_player->getCurrentPlaybackTime()),
            us2sec(core_player->getDuration()), buffering_percent,
            core_player->getVideoWidth(), core_player->getVideoHeight());

        auto* fmt = av_get_pix_fmt_name(last_video_frame.format());
        info += format_str("\nav_fmt = %s, frame = %s, decoder = %s, speed = %.2fx, volume = %d%%",
            fmt ? fmt : "unknown",
            frameTypeString(core_player->getFrameType()),
            decoderTypeString(core_player->getDecodeType()),
            speed_scale_i2d(core_player->getSpeed()),
            core_player->getVolume()
        );

        return info;
    }

    int getBufferingPercent() {
        return buffering_percent;
    }

private:
    void onStreamOpened(RmPlayer* player, RmOpenError error, int code) override {
        PLAYER_LOG("==== onStreamOpened, err = %s, code = %d\n", openErrorString(error), code);
        if (error == RM_OPEN_ERROR_NONE
            && player->hasVideo()
            && player->getVideoWidth() > 0
            && player->getVideoHeight() > 0) {
            first_frame_arrived = false;

            int w = player->getVideoWidth();
            int h = player->getVideoHeight();
            if (w > 1200) {
                w = 1200;
            }
            if (h > 900) {
                h = 900;
            }

            render_layer.resize(w, h);
        }
    };

    void onStreamClosed(RmPlayer* player, RmCloseReason reason, int error) override {
        PLAYER_LOG("==== onStreamClosed, reason = %s, error = %d\n", 
            closeReasonString(reason), error);
        render_layer.playerDidClosed();
        last_video_frame = RmVideoFrame();
    };

    void onBufferingStarted(RmPlayer* player) override {
        PLAYER_LOG("==== onBufferingStarted\n");
        buffering_percent = 0;
    };

    void onBufferingFinished(RmPlayer* player, bool success) override {
        PLAYER_LOG("==== onBufferingFinished, success = %d\n", success);
        buffering_percent = 100;
    };

    void onBufferingProgress(RmPlayer* player, int percent) override {
        buffering_percent = percent;
        //PLAYER_LOG("==== onBufferingProgress, percent = %d\n", percent);
    };

    void onSeekStarted(RmPlayer* player, int64_t pos) override {
        PLAYER_LOG("==== Playback onSeekStarted, pos = %.2f s\n", us2sec(pos));
        last_video_frame = RmVideoFrame();
    }

    void onSeekFinished(RmPlayer* player, int64_t pos, bool success) override {
        PLAYER_LOG("==== onSeekFinished, pos = %.2f s, success = %d\n", 
            us2sec(pos), success);
    };

    void onPlayStateChanged(RmPlayer* player, bool paused) override {
        PLAYER_LOG("==== onPlayStateChanged, paused = %d\n", paused);
    };

    void onPositionChanged(RmPlayer* player, int64_t pos, int64_t duration) override {
        //PLAYER_LOG("==== onPositionChanged, pos = %.2f s, duration = %.2f s\n",
         // us2sec(pos), us2sec(duration));
    };

    void onPlaybackFinished(RmPlayer* player) override {
        PLAYER_LOG("==== onPlaybackFinished\n");
    };

    void onPlaybackWarning(RmPlayer* player, RmWarningType w) override {
        PLAYER_LOG("==== onError, warning = %s\n", warningTypeString(w));
    };

    void onVideoRenderedFrame(RmPlayer* player, RmVideoFrame video_frame) override {
        if (!first_frame_arrived) {
            first_frame_arrived = true;
            PLAYER_LOG("==== onVideoRenderedFrame, first frame arrived, cost = %lld ms\n", now_time_ms() - open_time);
        }

        last_video_frame = video_frame;
        render_layer.renderFrame(video_frame);
        video_frame.release();
    };
}; // MediaPlayer