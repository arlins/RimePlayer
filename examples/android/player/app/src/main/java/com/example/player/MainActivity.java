package com.example.player;

import androidx.appcompat.app.ActionBar;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;

import android.graphics.Color;
import android.os.Bundle;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;

public class MainActivity extends AppCompatActivity {

    static {
        System.loadLibrary("avutil");
        System.loadLibrary("swresample");
        System.loadLibrary("swscale");
        System.loadLibrary("avcodec");
        System.loadLibrary("avformat");
        System.loadLibrary("avfilter");
        System.loadLibrary("player");
    }

    private FrameLayout rootLayout;
    private AndroidMediaPlayer mediaPlayer;
    private PlayerControlView controlView;
    private boolean initialOpenTriggered = false;

    private String getStreamUrl() {
        String localPath = "/storage/emulated/0/Download/MediaPlayer/moon-20s.mp4";
        String httpUrl = "http://192.168.31.187/moon-20s.mp4";
        String httpsUrl = "https://vjs.zencdn.net/v/oceans.mp4";
        return localPath;
    }

    private int dpToPx(float dp) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP,
                dp,
                getResources().getDisplayMetrics()
        ));
    }

    private void enableFullScreenNoTitle() {
        ActionBar actionBar = getSupportActionBar();
        if (actionBar != null) {
            actionBar.hide();
        }

        WindowCompat.setDecorFitsSystemWindows(getWindow(), false);
        View decorView = getWindow().getDecorView();
        WindowInsetsControllerCompat controller =
                WindowCompat.getInsetsController(getWindow(), decorView);

        if (controller != null) {
            controller.hide(WindowInsetsCompat.Type.systemBars());
            controller.setSystemBarsBehavior(
                    WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            );
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        Log.d("MainActivity", "[RM] MainActivity created");

        super.onCreate(savedInstanceState);
        enableFullScreenNoTitle();

        rootLayout = new FrameLayout(this);
        rootLayout.setBackgroundColor(Color.BLACK);
        rootLayout.setLayoutParams(new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
        ));
        rootLayout.setOnClickListener(v -> toggleControlVisibility());
        rootLayout.addOnLayoutChangeListener((v, left, top, right, bottom,
                                              oldLeft, oldTop, oldRight, oldBottom) -> {
            if ((right - left) != (oldRight - oldLeft) || (bottom - top) != (oldBottom - oldTop)) {
                updateSurfaceAspectRatio();
            }
        });

        // Create player
        mediaPlayer = new AndroidMediaPlayer(this);
        mediaPlayer.setOnPlayerEventListener(new AndroidMediaPlayer.OnPlayerEventListener() {
            @Override
            public void onStreamOpened(AndroidMediaPlayer.MpOpenError error, int code) {
                if (controlView != null) {
                    if (error != AndroidMediaPlayer.MpOpenError.MP_OPEN_ERROR_NONE) {
                        controlView.showDebugInfo(String.format("Open failed, error = %d, code = %d", error.value, code));
                    } else {
                        updateSurfaceAspectRatio();
                    }
                }
            }

            @Override
            public void onStreamClosed(AndroidMediaPlayer.MpCloseReason reason, int error) {
            }

            @Override
            public void onSeekStarted(long pos) {
                updateProgress();
            }

            @Override
            public void onSeekFinished(long pos, boolean success) {
                updateProgress();
            }

            @Override
            public void onBufferingStarted() {
            }

            @Override
            public void onBufferingFinished(boolean success) {
            }

            @Override
            public void onBufferingProgress(int percent) {
                if (controlView != null && mediaPlayer != null) {
                    controlView.showDebugInfo(mediaPlayer.getFrameDebugInfo());
                }
            }

            @Override
            public void onPlayStateChanged(boolean paused) {
            }

            @Override
            public void onPositionChanged(long pos, long duration) {
                if (controlView != null && mediaPlayer != null) {
                    controlView.showDebugInfo(mediaPlayer.getFrameDebugInfo());
                }
                updateProgress();
            }

            @Override
            public void onPlaybackFinished() {
            }

            @Override
            public void onPlaybackWarning(AndroidMediaPlayer.MpWarningType code) {
            }

            @Override
            public void onVideoFrameRendered() {
                updateSurfaceAspectRatio();
                if (controlView != null && mediaPlayer != null) {
                    controlView.showDebugInfo(mediaPlayer.getFrameDebugInfo());
                }
            }

            @Override
            public void onVideoDisplaySurfaceViewCreated() {
                if (!initialOpenTriggered && mediaPlayer != null) {
                    initialOpenTriggered = true;
                    mediaPlayer.setSpeed(1000);
                    mediaPlayer.setVolume(100);
                    mediaPlayer.isHardwareRendering = true;
                    mediaPlayer.open(getStreamUrl(), true);
                }
            }

            @Override
            public void onVideoDisplaySurfaceViewDestroyed() {
            }
        });

        FrameLayout.LayoutParams surfaceParams = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT,
                Gravity.CENTER
        );
        mediaPlayer.getDisplayView().setLayoutParams(surfaceParams);
        rootLayout.addView(mediaPlayer.getDisplayView());

        // Create control view
        controlView = new PlayerControlView(this);
        FrameLayout.LayoutParams controlParams = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM
        );
        controlView.setLayoutParams(controlParams);
        rootLayout.addView(controlView);
        setupControlCallbacks();

        setContentView(rootLayout);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            enableFullScreenNoTitle();
        }
    }

    @Override
    protected void onPause() {
        if (mediaPlayer != null) {
            mediaPlayer.onHostPause();
        }
        super.onPause();
    }

    @Override
    protected void onResume() {
        if (mediaPlayer != null) {
            mediaPlayer.onHostResume();
        }
        super.onResume();
    }

    @Override
    protected void onStart() {
        Log.d("MainActivity", "[RM] MainActivity start");

        if (mediaPlayer != null) {
            mediaPlayer.onHostStart();
        }
        super.onStart();
    }

    @Override
    protected void onStop() {
        Log.d("MainActivity", "[RM] MainActivity stop");
        if (mediaPlayer != null) {
            mediaPlayer.onHostStop();
        }
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        Log.d("MainActivity", "[RM] MainActivity destroyed");

        if (mediaPlayer != null) {
            mediaPlayer.close();
            mediaPlayer.release();
            mediaPlayer = null;
        }
        super.onDestroy();
    }

    private void updateSurfaceAspectRatio() {
        if (mediaPlayer == null || rootLayout == null) {
            return;
        }

        int containerW = rootLayout.getWidth();
        int containerH = rootLayout.getHeight();
        int videoW = mediaPlayer.getVideoWidth();
        int videoH = mediaPlayer.getVideoHeight();

        if (containerW <= 0 || containerH <= 0 || videoW <= 0 || videoH <= 0) {
            return;
        }

        double containerAspect = (double) containerW / (double) containerH;
        double videoAspect = (double) videoW / (double) videoH;

        int targetW;
        int targetH;
        if (videoAspect > containerAspect) {
            targetW = containerW;
            targetH = (int) Math.round(containerW / videoAspect);
        } else {
            targetH = containerH;
            targetW = (int) Math.round(containerH * videoAspect);
        }

        View displayView = mediaPlayer.getDisplayView();
        ViewGroup.LayoutParams currentLp = displayView.getLayoutParams();
        if (currentLp instanceof FrameLayout.LayoutParams) {
            FrameLayout.LayoutParams flp = (FrameLayout.LayoutParams) currentLp;
            if (flp.width == targetW && flp.height == targetH && flp.gravity == Gravity.CENTER) {
                return;
            }
            flp.width = targetW;
            flp.height = targetH;
            flp.gravity = Gravity.CENTER;
            displayView.setLayoutParams(flp);
        }
    }

    private void toggleControlVisibility() {
        if (controlView == null) return;
        boolean isFadingOut = controlView.getVisibility() == View.VISIBLE && controlView.getAlpha() > 0.5f;
        if (!isFadingOut) {
            controlView.setVisibility(View.VISIBLE);
            controlView.setAlpha(0f);
        }
        controlView.animate()
                .alpha(isFadingOut ? 0f : 1f)
                .setDuration(200)
                .withEndAction(() -> {
                    if (isFadingOut && controlView != null) {
                        controlView.setVisibility(View.GONE);
                    }
                })
                .start();
    }

    private void updateProgress() {
        if (mediaPlayer != null && controlView != null) {
            long duration = mediaPlayer.getDuration();
            if (duration > 0) {
                double progress = (double) mediaPlayer.getPlaybackTime() / (double) duration;
                controlView.setProgressValue(progress);
            }
        }
    }

    private void setupControlCallbacks() {
        controlView.onPlayPauseTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.togglePlayPause();
        };

        controlView.onSeekBackwardTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.seekToOffset(-5000000L);
        };

        controlView.onSeekForwardTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.seekToOffset(5000000L);
        };

        controlView.onSeekZeroTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.seek(0L);
        };

        controlView.onSeekEndTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.seek(mediaPlayer.getDuration());
        };

        controlView.onOpenTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.open(getStreamUrl(), true);
        };

        controlView.onCloseTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.close();
        };

        controlView.onReplayTapped = () -> {
            if (mediaPlayer != null) {
                mediaPlayer.seek(0L);
                mediaPlayer.play();
            }
        };

        controlView.onReopenTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.reopen();
        };

        controlView.onReloadTapped = () -> {
            if (mediaPlayer != null) mediaPlayer.reload();
        };

        controlView.onSpeedTapped = () -> {
            if (mediaPlayer == null) return;
            int currentSpeed = mediaPlayer.getSpeed();
            if (currentSpeed == 1000) mediaPlayer.setSpeed(2000);
            else if (currentSpeed == 2000) mediaPlayer.setSpeed(500);
            else mediaPlayer.setSpeed(1000);
        };

        controlView.onVolumeTapped = () -> {
            if (mediaPlayer == null) return;
            int currentVol = mediaPlayer.getVolume();
            if (currentVol > 50) mediaPlayer.setVolume(50);
            else if (currentVol > 0) mediaPlayer.setVolume(0);
            else mediaPlayer.setVolume(100);
        };

        controlView.onSeekChanged = (progress, tracking) -> {
            if (!tracking && mediaPlayer != null) {
                long pos = Math.round(mediaPlayer.getDuration() * progress);
                mediaPlayer.seek(pos);
            }
        };

        controlView.onDebugTapped = () -> {
            if (mediaPlayer != null) {
                Log.d("MainActivity", String.format("[RM] [DebugRuntimeInfo] \n%s\n", mediaPlayer.getDebugRuntimeInfo()));
            }
        };
    }
}