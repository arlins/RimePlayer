package com.example.player;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.SeekBar;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

public class PlayerControlView extends FrameLayout {

    public interface OnSeekChangedListener {
        void onSeekChanged(double progress, boolean isTracking);
    }

    public Runnable onPlayPauseTapped;
    public Runnable onSeekBackwardTapped;
    public Runnable onSeekForwardTapped;
    public Runnable onSeekZeroTapped;
    public Runnable onSeekEndTapped;
    public Runnable onOpenTapped;
    public Runnable onCloseTapped;

    public Runnable onReplayTapped;
    public Runnable onReopenTapped;
    public Runnable onReloadTapped;
    public Runnable onSpeedTapped;
    public Runnable onVolumeTapped;
    public Runnable onDebugTapped;

    public OnSeekChangedListener onSeekChanged;

    private static final int PROGRESS_MAX = 10000;

    private SeekBar progressBar;
    private TextView debugLabel1;
    private TextView debugLabel2;
    private final List<List<Button>> buttonRows = new ArrayList<>();
    private boolean isTracking = false;

    public PlayerControlView(Context context) {
        super(context);
        setBackgroundColor(Color.argb(153, 0, 0, 0));
        setClickable(true);
        initSubviews(context);
    }

    private float dp(float value) {
        return TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP,
                value,
                getResources().getDisplayMetrics()
        );
    }

    private void initSubviews(Context context) {
        progressBar = new SeekBar(context);
        progressBar.setMax(PROGRESS_MAX);
        progressBar.setProgress(0);
        progressBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {
                isTracking = true;
                if (onSeekChanged != null) {
                    onSeekChanged.onSeekChanged(seekBar.getProgress() / (double) PROGRESS_MAX, true);
                }
            }

            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                if (fromUser && onSeekChanged != null) {
                    onSeekChanged.onSeekChanged(progress / (double) PROGRESS_MAX, isTracking);
                }
            }

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
                isTracking = false;
                if (onSeekChanged != null) {
                    onSeekChanged.onSeekChanged(seekBar.getProgress() / (double) PROGRESS_MAX, false);
                }
            }
        });
        addView(progressBar);

        String[][] rowTitles = {
                {"Play/Pause", "-5s", "+5s", "Seek 0", "Seek End", "Open", "Close"},
                {"Replay", "Reopen", "Reload", "Speed", "Volume", "Debug", ""}
        };

        for (String[] titles : rowTitles) {
            List<Button> rowButtons = new ArrayList<>();
            for (String title : titles) {
                Button btn = new Button(context);
                if (title.isEmpty()) {
                    btn.setVisibility(View.GONE);
                }
                btn.setText(title);
                btn.setAllCaps(false);
                btn.setSingleLine(true);
                btn.setTextColor(Color.WHITE);
                btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
                btn.setTypeface(Typeface.defaultFromStyle(Typeface.BOLD));
                btn.setGravity(Gravity.CENTER);
                btn.setPadding((int) dp(2f), 0, (int) dp(2f), 0);
                btn.setMinWidth(0);
                btn.setMinimumWidth(0);
                btn.setMinHeight(0);
                btn.setMinimumHeight(0);

                GradientDrawable bg = new GradientDrawable();
                bg.setColor(Color.argb(64, 255, 255, 255));
                bg.setStroke((int) dp(1f), Color.WHITE);
                bg.setCornerRadius(dp(8f));
                btn.setBackground(bg);

                btn.setOnClickListener(v -> handleButtonClicked(title));
                addView(btn);
                rowButtons.add(btn);
            }
            buttonRows.add(rowButtons);
        }

        debugLabel1 = new TextView(context);
        debugLabel1.setText("Player Ready");
        debugLabel1.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        debugLabel1.setTextColor(Color.WHITE);
        debugLabel1.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
        debugLabel1.setTypeface(Typeface.MONOSPACE);
        debugLabel1.setSingleLine(true);
        addView(debugLabel1);

        debugLabel2 = new TextView(context);
        debugLabel2.setText("Waiting for frame...");
        debugLabel2.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        debugLabel2.setTextColor(Color.argb(220, 255, 255, 255));
        debugLabel2.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
        debugLabel2.setTypeface(Typeface.MONOSPACE);
        debugLabel2.setSingleLine(true);
        addView(debugLabel2);
    }

    private int getHorizontalPadding() {
        return (int) dp(40f);
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int width = MeasureSpec.getSize(widthMeasureSpec);
        int padding = getHorizontalPadding();
        int spacingX = (int) dp(6f);
        int rowHeight = (int) dp(28f);
        int spacingY = (int) dp(6f);

        int contentWidth = Math.max(0, width - padding * 2);
        int progressHeight = (int) dp(24f);
        measureChild(
                progressBar,
                MeasureSpec.makeMeasureSpec(contentWidth, MeasureSpec.EXACTLY),
                MeasureSpec.makeMeasureSpec(progressHeight, MeasureSpec.EXACTLY)
        );

        int cols = 7;
        int btnWidth = Math.max((int) dp(48f), (contentWidth - spacingX * (cols - 1)) / cols);
        for (List<Button> rowButtons : buttonRows) {
            for (Button btn : rowButtons) {
                if (btn.getVisibility() == View.GONE) continue;
                measureChild(
                        btn,
                        MeasureSpec.makeMeasureSpec(btnWidth, MeasureSpec.EXACTLY),
                        MeasureSpec.makeMeasureSpec(rowHeight, MeasureSpec.EXACTLY)
                );
            }
        }

        int labelHeight = (int) dp(18f);
        int labelSpecW = MeasureSpec.makeMeasureSpec(contentWidth, MeasureSpec.EXACTLY);
        int labelSpecH = MeasureSpec.makeMeasureSpec(labelHeight, MeasureSpec.EXACTLY);
        measureChild(debugLabel1, labelSpecW, labelSpecH);
        measureChild(debugLabel2, labelSpecW, labelSpecH);

        int totalHeight = (int) dp(8f)
                + progressHeight
                + (int) dp(6f)
                + buttonRows.size() * rowHeight
                + Math.max(0, buttonRows.size() - 1) * spacingY
                + (int) dp(4f)
                + labelHeight * 2
                + (int) dp(8f);

        int resolvedHeight = resolveSize(totalHeight, heightMeasureSpec);
        setMeasuredDimension(width, resolvedHeight);
    }

    @Override
    protected void onLayout(boolean changed, int left, int top, int right, int bottom) {
        int totalWidth = right - left;
        if (totalWidth <= 0) return;

        int padding = getHorizontalPadding();
        int spacingX = (int) dp(6f);
        int rowHeight = (int) dp(28f);
        int spacingY = (int) dp(6f);

        int contentWidth = Math.max(0, totalWidth - padding * 2);
        int progressTop = (int) dp(8f);
        int progressHeight = (int) dp(24f);
        progressBar.layout(padding, progressTop, padding + contentWidth, progressTop + progressHeight);

        int startY = progressTop + progressHeight + (int) dp(6f);
        int cols = 7;
        int btnWidth = Math.max((int) dp(48f), (contentWidth - spacingX * (cols - 1)) / cols);

        for (int rowIndex = 0; rowIndex < buttonRows.size(); rowIndex++) {
            List<Button> rowButtons = buttonRows.get(rowIndex);
            int currentY = startY + rowIndex * (rowHeight + spacingY);
            for (int colIndex = 0; colIndex < rowButtons.size(); colIndex++) {
                Button btn = rowButtons.get(colIndex);
                if (btn.getVisibility() == View.GONE) continue;
                int currentX = padding + colIndex * (btnWidth + spacingX);
                btn.layout(currentX, currentY, currentX + btnWidth, currentY + rowHeight);
            }
        }

        int labelY = startY + buttonRows.size() * rowHeight + Math.max(0, buttonRows.size() - 1) * spacingY + (int) dp(4f);
        int labelHeight = (int) dp(18f);
        debugLabel1.layout(padding, labelY, padding + contentWidth, labelY + labelHeight);
        debugLabel2.layout(padding, labelY + labelHeight, padding + contentWidth, labelY + labelHeight * 2);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        super.onTouchEvent(event);
        return true;
    }

    private void handleButtonClicked(String title) {
        if (title == null || title.isEmpty()) return;

        switch (title) {
            case "Play/Pause":
                if (onPlayPauseTapped != null) onPlayPauseTapped.run();
                break;
            case "-5s":
                if (onSeekBackwardTapped != null) onSeekBackwardTapped.run();
                break;
            case "+5s":
                if (onSeekForwardTapped != null) onSeekForwardTapped.run();
                break;
            case "Seek 0":
                if (onSeekZeroTapped != null) onSeekZeroTapped.run();
                break;
            case "Seek End":
                if (onSeekEndTapped != null) onSeekEndTapped.run();
                break;
            case "Open":
                if (onOpenTapped != null) onOpenTapped.run();
                break;
            case "Close":
                if (onCloseTapped != null) onCloseTapped.run();
                break;
            case "Replay":
                if (onReplayTapped != null) onReplayTapped.run();
                break;
            case "Reopen":
                if (onReopenTapped != null) onReopenTapped.run();
                break;
            case "Reload":
                if (onReloadTapped != null) onReloadTapped.run();
                break;
            case "Speed":
                if (onSpeedTapped != null) onSpeedTapped.run();
                break;
            case "Volume":
                if (onVolumeTapped != null) onVolumeTapped.run();
                break;
            case "Debug":
                if (onDebugTapped != null) onDebugTapped.run();
                break;
            default:
                break;
        }
    }

    public void setProgressValue(double progress) {
        if (!isTracking) {
            double clamped = Math.max(0.0, Math.min(1.0, progress));
            progressBar.setProgress((int) Math.round(clamped * PROGRESS_MAX));
        }
    }

    public void showDebugInfo(String info) {
        if (info == null || info.trim().isEmpty()) {
            debugLabel1.setText("");
            debugLabel2.setText("");
            return;
        }
        String[] lines = info.split("\n", -1);
        debugLabel1.setText(lines.length > 0 ? lines[0] : "");
        debugLabel2.setText(lines.length > 1 ? lines[1] : "");
    }
}