/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file defines the player's callback APIs.
 *******************************************************************/

#pragma once
#include "rm_core_public.h"

NAMESPACE_RIME_BEGIN

class RmPlayer;
class RmPlaybackObserver {
public:
    virtual ~RmPlaybackObserver() = default;

    // Stream
    virtual void onStreamOpened(RmPlayer* player, RmOpenError error, int code) = 0;
    virtual void onStreamClosed(RmPlayer* player, RmCloseReason reason, int error) = 0;

    // Seek
    virtual void onSeekStarted(RmPlayer* player, int64_t pos) = 0;
    virtual void onSeekFinished(RmPlayer* player, int64_t pos, bool success) = 0;

    // Buffering
    virtual void onBufferingStarted(RmPlayer* player) = 0;
    virtual void onBufferingFinished(RmPlayer* player, bool success) = 0;
    virtual void onBufferingProgress(RmPlayer* player, int percent) = 0;

    virtual void onPlayStateChanged(RmPlayer* player, bool paused) = 0; // Play state
    virtual void onPositionChanged(RmPlayer* player, int64_t pos, int64_t duration) = 0; // Position
    virtual void onPlaybackFinished(RmPlayer* player) = 0; // Finished
    virtual void onPlaybackWarning(RmPlayer* player, RmWarningType code) = 0; // Warning

    // Video frame
    virtual void onVideoRenderedFrame(RmPlayer* player, RmVideoFrame frame) = 0;
};

NAMESPACE_RIME_END