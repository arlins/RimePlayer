package com.example.player;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.util.Log;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

public class AndroidMediaPlayer {
    // MpOpenError
    public enum MpOpenError {
        MP_OPEN_ERROR_NONE(0),
        MP_OPEN_ERROR_STREAM_OPEN_FAILED(1),
        MP_OPEN_ERROR_INVALID_VIDEO_STREAM(2),
        MP_OPEN_ERROR_VIDEO_DECODER_INIT_FAILED(3),
        MP_OPEN_ERROR_VIDEO_RENDERER_INIT_FAILED(4),
        MP_OPEN_ERROR_INVALID_AUDIO_STREAM(5),
        MP_OPEN_ERROR_AUDIO_DECODER_INIT_FAILED(6),
        MP_OPEN_ERROR_AUDIO_RENDERER_INIT_FAILED(7),
        MP_OPEN_ERROR_CLOSED(8),

        MP_OPEN_ERROR_INPUT_PARAMS_INVALID(1000),
        MP_OPEN_ERROR_NO_SURFACE(1001);

        public final int value;

        MpOpenError(int value) {
            this.value = value;
        }

        public static MpOpenError fromValue(int value) {
            for (MpOpenError item : values()) {
                if (item.value == value) {
                    return item;
                }
            }
            return MP_OPEN_ERROR_NONE;
        }
    }

    // MpWarningType
    public enum MpWarningType {
        MP_WARNING_NONE(0);

        public final int value;

        MpWarningType(int value) {
            this.value = value;
        }

        public static MpWarningType fromValue(int value) {
            for (MpWarningType item : values()) {
                if (item.value == value) {
                    return item;
                }
            }
            return MP_WARNING_NONE;
        }
    }

    // MpCloseReason
    public enum MpCloseReason {
        MP_CLOSE_REASON_USER_ABORT(0),
        MP_CLOSE_REASON_OPEN_FAILED(1),
        MP_CLOSE_REASON_READ_STREAM_ERROR(2),
        MP_CLOSE_REASON_REOPEN(3),
        MP_CLOSE_REASON_RELOAD(4),
        MP_CLOSE_REASON_AUDIO_DECODE_ERROR(5),
        MP_CLOSE_REASON_VIDEO_DECODE_ERROR(6),

        MP_CLOSE_REASON_UNKOWN(0xFFFF);

        public final int value;

        MpCloseReason(int value) {
            this.value = value;
        }

        public static MpCloseReason fromValue(int value) {
            for (MpCloseReason item : values()) {
                if (item.value == value) {
                    return item;
                }
            }
            return MP_CLOSE_REASON_UNKOWN;
        }
    }

    // OnPlayerEventListener
    public interface OnPlayerEventListener {
        void onStreamOpened(MpOpenError error, int code);
        void onStreamClosed(MpCloseReason reason, int error);
        void onSeekStarted(long pos);
        void onSeekFinished(long pos, boolean success);
        void onBufferingStarted();
        void onBufferingFinished(boolean success);
        void onBufferingProgress(int percent);
        void onPlayStateChanged(boolean paused);
        void onPositionChanged(long pos, long duration);
        void onPlaybackFinished();
        void onPlaybackWarning(MpWarningType code);
        void onVideoFrameRendered();

        void onVideoDisplaySurfaceViewCreated();
        void onVideoDisplaySurfaceViewDestroyed();
    }

    // Members
    private final android.widget.FrameLayout displayContainer;
    private final SurfaceView surfaceView;
    private final android.widget.ImageView snapshotImageView;
    private Bitmap lastSnapshotBitmap = null;
    private final Object bitmapLock = new Object();
    private long renderFrameCountAfterShowSnapshot = 0L;

    private OnPlayerEventListener eventListener;
    private long playerHandle = 0L;
    private String streamUrl;
    private boolean shouldRestorePlay = false;
    private boolean shouldRenderLastFrame = false;
    private boolean shouldResumePlayer = false;

    public boolean isHardwareRendering = false;

    // AndroidMediaPlayer
    public AndroidMediaPlayer(Context context) {
        this.displayContainer = new android.widget.FrameLayout(context);

        this.surfaceView = new SurfaceView(context);
        this.displayContainer.addView(this.surfaceView, new android.widget.FrameLayout.LayoutParams(
                android.widget.FrameLayout.LayoutParams.MATCH_PARENT,
                android.widget.FrameLayout.LayoutParams.MATCH_PARENT));

        this.snapshotImageView = new android.widget.ImageView(context);
        this.snapshotImageView.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
        this.snapshotImageView.setVisibility(android.view.View.GONE);
        this.displayContainer.addView(this.snapshotImageView, new android.widget.FrameLayout.LayoutParams(
                android.widget.FrameLayout.LayoutParams.MATCH_PARENT,
                android.widget.FrameLayout.LayoutParams.MATCH_PARENT));

        this.playerHandle = nativeCreatePlayer(this);
        initSurfaceHolderCallback();
    }

    public SurfaceView getSurfaceView() {
        return surfaceView;
    }

    public android.view.View getDisplayView() {
        return displayContainer;
    }

    public void setOnPlayerEventListener(OnPlayerEventListener listener) {
        this.eventListener = listener;
    }

    public void clearSnapshotBitmap() {
        synchronized (bitmapLock) {
            if (lastSnapshotBitmap != null && !lastSnapshotBitmap.isRecycled()) {
                lastSnapshotBitmap.recycle();
            }
            lastSnapshotBitmap = null;
        }
    }

    public void captureSnapshotBitmap() {
        if (android.os.Build.VERSION.SDK_INT < android.os.Build.VERSION_CODES.O || surfaceView == null) {
            return;
        }
        SurfaceHolder holder = surfaceView.getHolder();
        Surface surface = holder != null ? holder.getSurface() : null;
        if (surface == null || !surface.isValid()) {
            return;
        }

        int w = surfaceView.getWidth();
        int h = surfaceView.getHeight();
        if (w <= 0 || h <= 0) {
            return;
        }

        Bitmap tempBitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        android.view.PixelCopy.request(
                surfaceView,
                tempBitmap,
                copyResult -> {
                    if (copyResult == android.view.PixelCopy.SUCCESS) {
                        synchronized (bitmapLock) {
                            if (lastSnapshotBitmap != null && !lastSnapshotBitmap.isRecycled()) {
                                lastSnapshotBitmap.recycle();
                            }
                            lastSnapshotBitmap = tempBitmap;
                        }
                    } else {
                        tempBitmap.recycle();
                    }
                },
                new android.os.Handler(android.os.Looper.getMainLooper())
        );
    }

    private void drawSnapshotToSurfaceSync(SurfaceHolder holder) {
        if (holder == null) {
            return;
        }
        Surface surface = holder.getSurface();
        if (surface == null || !surface.isValid()) {
            return;
        }

        Bitmap snapshotCopy = null;
        synchronized (bitmapLock) {
            if (lastSnapshotBitmap != null && !lastSnapshotBitmap.isRecycled()) {
                snapshotCopy = lastSnapshotBitmap.copy(Bitmap.Config.ARGB_8888, false);
            }
        }

        if (snapshotCopy == null) {
            return;
        }

        Canvas canvas = null;
        try {
            canvas = holder.lockCanvas();
            if (canvas != null) {
                canvas.drawColor(android.graphics.Color.BLACK);

                int cw = canvas.getWidth();
                int ch = canvas.getHeight();
                int bw = snapshotCopy.getWidth();
                int bh = snapshotCopy.getHeight();
                if (cw > 0 && ch > 0 && bw > 0 && bh > 0) {
                    float scale = Math.min((float) cw / bw, (float) ch / bh);
                    int dstW = Math.round(bw * scale);
                    int dstH = Math.round(bh * scale);
                    int left = (cw - dstW) / 2;
                    int top = (ch - dstH) / 2;
                    android.graphics.Rect dstRect = new android.graphics.Rect(left, top, left + dstW, top + dstH);
                    canvas.drawBitmap(snapshotCopy, null, dstRect, null);
                }
            }
        } catch (Exception e) {
            Log.e("AMediaPlayer", "[RM] Failed to draw snapshot to surface", e);
        } finally {
            if (canvas != null) {
                try {
                    holder.unlockCanvasAndPost(canvas);
                } catch (Exception e) {
                    Log.e("AMediaPlayer", "[RM] Failed to unlock canvas after drawing snapshot", e);
                }
            }
            if (!snapshotCopy.isRecycled()) {
                snapshotCopy.recycle();
            }
        }
    }

    private void hideSnapshotImageViewNow() {
        if (snapshotImageView != null && snapshotImageView.getVisibility() != android.view.View.GONE) {
            clearSnapshotBitmap();
            snapshotImageView.setImageBitmap(null);
            snapshotImageView.setVisibility(android.view.View.GONE);
        }
    }

    private void renderSnapshotBitmap() {
        if (snapshotImageView == null) {
            return;
        }

        Bitmap targetBitmap;
        synchronized (bitmapLock) {
            if (lastSnapshotBitmap == null || lastSnapshotBitmap.isRecycled()) {
                return;
            }
            targetBitmap = lastSnapshotBitmap;
        }

        renderFrameCountAfterShowSnapshot = 0;
        snapshotImageView.setImageBitmap(targetBitmap);
        snapshotImageView.setVisibility(android.view.View.VISIBLE);
    }

    public  void onHostStart() {
        Log.d("AMediaPlayer","[RM] onHostStart");

        if (playerHandle != 0L) {
            if (shouldRestorePlay) {
                shouldRestorePlay = false;
                play();
            }
        }
    }

    public  void onHostStop() {
        Log.d("AMediaPlayer","[RM] onHostStop");

        if (playerHandle != 0L) {
            shouldRestorePlay = isPlaying();
            pause();
        }
    }

    public  void onHostPause() {
        Log.d("AMediaPlayer","[RM] onHostPause");
        if (playerHandle != 0L) {
            shouldRenderLastFrame = true;
            captureSnapshotBitmap();
        }
    }

    public  void onHostResume() {
        Log.d("AMediaPlayer","[RM] onHostResume");
    }

    public void open(String url, boolean autoPlay) {
        open(url, autoPlay, 0);
    }

    public void open(String url, boolean autoPlay, long seekPos) {
        streamUrl = url;

        if (playerHandle == 0L) {
            Surface surface = surfaceView.getHolder().getSurface();
            playerHandle = nativeCreatePlayer(this);
            nativeSetSurface(playerHandle, surface);
        }

        if (playerHandle != 0L) {
            nativeOpen(playerHandle, url, autoPlay, isHardwareRendering, seekPos);
        }
    }

    public void reopen() {
        if (playerHandle != 0L) {
            close();
            open(streamUrl, true,  0);
        }
    }

    public void reload() {
        if (playerHandle != 0L) {
            long pos = getPlaybackTime();
            boolean playing = isPlaying();
            close();
            open(streamUrl, playing, pos);
        }
    }

    public void close() {
        if (playerHandle != 0L) {
            nativeClose(playerHandle);
        }
    }

    public void play() {
        if (playerHandle != 0L) {
            nativePlay(playerHandle);
        }
    }

    public void pause() {
        if (playerHandle != 0L) {
            nativePause(playerHandle);
        }
    }

    public void togglePlayPause() {
        if (playerHandle != 0L) {
            nativeTogglePlayPause(playerHandle);
        }
    }

    public void seek(long posUs) {
        if (playerHandle != 0L) {
            nativeSeek(playerHandle, posUs);
        }
    }

    public void seekToOffset(long offsetUs) {
        if (playerHandle != 0L) {
            nativeSeekToOffset(playerHandle, offsetUs);
        }
    }

    public void setSpeed(int speed) {
        if (playerHandle != 0L) {
            nativeSetSpeed(playerHandle, speed);
        }
    }

    public int getSpeed() {
        if (playerHandle == 0L) return 1000;
        return nativeGetSpeed(playerHandle);
    }

    public void setVolume(int volume) {
        if (playerHandle != 0L) {
            nativeSetVolume(playerHandle, volume);
        }
    }

    public int getVolume() {
        if (playerHandle == 0L) return 100;
        return nativeGetVolume(playerHandle);
    }

    public long getPlaybackTime() {
        if (playerHandle == 0L) return 0L;
        return nativeGetPlaybackTime(playerHandle);
    }

    public long getDuration() {
        if (playerHandle == 0L) return 0L;
        return nativeGetDuration(playerHandle);
    }

    public boolean isPlaying() {
        if (playerHandle == 0L) return false;
        return nativeIsPlaying(playerHandle);
    }

    public boolean isOpened() {
        if (playerHandle == 0L) return false;
        return nativeIsOpened(playerHandle);
    }

    public boolean isSuspended() {
        if (playerHandle == 0L) return false;
        return nativeIsSuspended(playerHandle);
    }

    public boolean isPlaybackFinished() {
        if (playerHandle == 0L) return false;
        return nativeIsPlaybackFinished(playerHandle);
    }

    public int getVideoWidth() {
        if (playerHandle == 0L) return 0;
        return nativeGetVideoWidth(playerHandle);
    }

    public int getVideoHeight() {
        if (playerHandle == 0L) return 0;
        return nativeGetVideoHeight(playerHandle);
    }

    public String getDebugRuntimeInfo() {
        if (playerHandle == 0L) return "";
        return nativeGetDebugRuntimeInfo(playerHandle);
    }

    public String getFrameDebugInfo() {
        if (playerHandle == 0L) return null;
        return nativeGetFrameDebugInfo(playerHandle);
    }

    public void release() {
        hideSnapshotImageViewNow();

        if (playerHandle != 0L) {
            nativeDestroyPlayer(playerHandle);
        }
        playerHandle = 0L;
    }

    private void initSurfaceHolderCallback() {
        surfaceView.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override
            public void surfaceCreated(SurfaceHolder holder) {
                Log.d("AMediaPlayer", String.format(
                        "[RM] Surface created, hardware=%b, should_resume = %b",isHardwareRendering, shouldResumePlayer));

                if (playerHandle != 0L) {
                    nativeSetSurface(playerHandle, holder.getSurface());
                }

                if (eventListener != null) {
                    eventListener.onVideoDisplaySurfaceViewCreated();
                }

                // Resume player and rebuild video decoder
                if (playerHandle != 0L) {
                    if (shouldResumePlayer) {
                        nativeResume(playerHandle);

                        if (shouldRenderLastFrame) {
                            shouldRenderLastFrame = false;
                            renderSnapshotBitmap();
                        }

                        if (isHardwareRendering) {
                            nativeRebuildVideoDecoder(playerHandle, holder.getSurface());
                        }
                    }
                }
            }

            @Override
            public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
                if (playerHandle != 0L) {
                    nativeSurfaceChanged(playerHandle, width, height);
                }
            }

            @Override
            public void surfaceDestroyed(SurfaceHolder holder) {
                if (playerHandle != 0L) {
                    nativeSetSurface(playerHandle, null);
                    nativeSuspend(playerHandle);
                    shouldResumePlayer = true;

                    Log.d("AMediaPlayer", String.format(
                            "[RM] Surface destroyed, hardware=%b, should_resume = %b",isHardwareRendering, shouldResumePlayer));
                }

                if (eventListener != null) {
                    eventListener.onVideoDisplaySurfaceViewDestroyed();
                }
            }
        });
    }

    // Native callbacks
    private void onStreamOpenedFromNative(int error, int code) {
        if (eventListener != null) {
            eventListener.onStreamOpened(MpOpenError.fromValue(error), code);
        }
    }

    private void onStreamClosedFromNative(int reason, int error) {
        if (eventListener != null) {
            eventListener.onStreamClosed(MpCloseReason.fromValue(reason), error);
        }
    }

    private void onSeekStartedFromNative(long pos) {
        if (eventListener != null) {
            eventListener.onSeekStarted(pos);
        }
    }

    private void onSeekFinishedFromNative(long pos, boolean success) {
        if (eventListener != null) {
            eventListener.onSeekFinished(pos, success);
        }
    }

    private void onBufferingStartedFromNative() {
        if (eventListener != null) {
            eventListener.onBufferingStarted();
        }
    }

    private void onBufferingFinishedFromNative(boolean success) {
        if (eventListener != null) {
            eventListener.onBufferingFinished(success);
        }
    }

    private void onBufferingProgressFromNative(int percent) {
        if (eventListener != null) {
            eventListener.onBufferingProgress(percent);
        }
    }

    private void onPlayStateChangedFromNative(boolean paused) {
        if (eventListener != null) {
            eventListener.onPlayStateChanged(paused);
        }
    }

    private void onPositionChangedFromNative(long pos, long duration) {
        if (eventListener != null) {
            eventListener.onPositionChanged(pos, duration);
        }
    }

    private void onPlaybackFinishedFromNative() {
        if (eventListener != null) {
            eventListener.onPlaybackFinished();
        }
    }

    private void onPlaybackWarningFromNative(int code) {
        if (eventListener != null) {
            eventListener.onPlaybackWarning(MpWarningType.fromValue(code));
        }
    }

    private void onVideoFrameRenderedFromNative() {
        renderFrameCountAfterShowSnapshot = renderFrameCountAfterShowSnapshot + 1;
        if (isHardwareRendering) {
            if (renderFrameCountAfterShowSnapshot >= 7) {
                hideSnapshotImageViewNow();
            }
        } else {
            hideSnapshotImageViewNow();
        }

        if (eventListener != null) {
            eventListener.onVideoFrameRendered();
        }
    }

    // Native APIs
    private native long nativeCreatePlayer(AndroidMediaPlayer playerObj);
    private native void nativeDestroyPlayer(long playerHandle);
    private native void nativeSetSurface(long playerHandle, Surface surface);
    private native void nativeSurfaceChanged(long playerHandle, int width, int height);

    private native void nativeOpen(long playerHandle, String url, boolean autoPlay, boolean hardwareRendering, long seek_pos);
    private native void nativeClose(long playerHandle);
    private native void nativePlay(long playerHandle);
    private native void nativePause(long playerHandle);
    private native void nativeSuspend(long playerHandle);
    private native void nativeResume(long playerHandle);
    private native void nativeTogglePlayPause(long playerHandle);
    private native void nativeSeek(long playerHandle, long posUs);
    private native void nativeSeekToOffset(long playerHandle, long offsetUs);

    private native void nativeSetSpeed(long playerHandle, int speed);
    private native int nativeGetSpeed(long playerHandle);
    private native void nativeSetVolume(long playerHandle, int volume);
    private native int nativeGetVolume(long playerHandle);

    private native long nativeGetPlaybackTime(long playerHandle);
    private native long nativeGetDuration(long playerHandle);
    private native boolean nativeIsPlaying(long playerHandle);
    private native boolean nativeIsSuspended(long playerHandle);
    private native boolean nativeIsOpened(long playerHandle);
    private native boolean nativeIsPlaybackFinished(long playerHandle);
    private native int nativeGetVideoWidth(long playerHandle);
    private native int nativeGetVideoHeight(long playerHandle);
    private native String nativeGetDebugRuntimeInfo(long playerHandle);
    private native String nativeGetFrameDebugInfo(long playerHandle);
    private  native  void nativeRebuildVideoDecoder(long playerHandle, Surface surface);
}