#pragma once
#include <windows.h>
#include <windowsx.h>
#include <gdiplus.h>
#include <functional>
#include <vector>
#include <string>

#pragma comment(lib, "gdiplus.lib")

class PlayerControlView {
public:
    struct ButtonItem {
        std::string title;
        RECT rect{ 0, 0, 0, 0 };
        std::function<void()> onClick;
    };

    std::function<void()> onPlayPauseTapped;
    std::function<void()> onSeekBackwardTapped;
    std::function<void()> onSeekForwardTapped;
    std::function<void()> onSeekZeroTapped;
    std::function<void()> onSeekEndTapped;
    std::function<void()> onOpenTapped;
    std::function<void()> onCloseTapped;
    std::function<void()> onReplayTapped;
    std::function<void()> onReopenTapped;
    std::function<void()> onReloadTapped;
    std::function<void()> onSpeedTapped;
    std::function<void()> onVolumeTapped;
    std::function<void()> onDebugTapped;
    std::function<void(double progress, bool isTracking)> onSeekChanged;

    PlayerControlView() {
    }

    ~PlayerControlView() {
        destroy();
    }

    bool init(HWND ownerHwnd, HINSTANCE hInstance) {
        m_ownerHwnd = ownerHwnd;
        const char* kClassName = "PlayerControlViewWnd";

        WNDCLASSEXA wc = { sizeof(WNDCLASSEXA) };
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        RegisterClassExA(&wc);

        m_hwnd = CreateWindowExA(
            WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            kClassName,
            nullptr,
            WS_POPUP,
            0, 0, 640, 150,
            ownerHwnd,
            nullptr,
            hInstance,
            this
        );
        if (!m_hwnd) {
            return false;
        }

        buildButtons();
        syncToOwner(false);
        return true;
    }

    bool isOwnerActive() const {
        if (!m_ownerHwnd || !IsWindow(m_ownerHwnd)) {
            return false;
        }
        HWND fg = GetForegroundWindow();
        if (!fg) {
            return false;
        }
        if (fg == m_ownerHwnd || fg == m_hwnd) {
            return true;
        }
        return IsChild(m_ownerHwnd, fg) != FALSE;
    }

    void show(bool visible) {
        if (!m_hwnd) {
            return;
        }
        if (visible) {
            if (!isOwnerActive()) {
                ShowWindow(m_hwnd, SW_HIDE);
                return;
            }
            syncToOwner(true);
            ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
            renderLayered();
        } else {
            m_isTracking = false;
            ShowWindow(m_hwnd, SW_HIDE);
        }
    }

    bool isVisible() const {
        return m_hwnd && IsWindowVisible(m_hwnd) != FALSE;
    }

    HWND getHWND() const { return m_hwnd; }

    void syncToOwner(bool keepVisibleIfShown = true) {
        if (!m_hwnd || !m_ownerHwnd) {
            return;
        }
        RECT client;
        if (!GetClientRect(m_ownerHwnd, &client)) {
            return;
        }

        int w = client.right - client.left;
        int h = 150;
        if (w <= 0) {
            return;
        }

        POINT topLeft{ 0, (client.bottom - client.top) - h };
        ClientToScreen(m_ownerHwnd, &topLeft);

        m_width = w;
        m_height = h;
        layoutButtons(w, h);

        UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        if (!keepVisibleIfShown || !IsWindowVisible(m_hwnd)) {
            flags |= SWP_HIDEWINDOW;
        }
        SetWindowPos(m_hwnd, HWND_TOPMOST, topLeft.x, topLeft.y, w, h, flags);
        if (IsWindowVisible(m_hwnd)) {
            renderLayered();
        }
    }

    void setProgressValue(double progress) {
        if (!m_isTracking) {
            m_progress = progress < 0.0 ? 0.0 : (progress > 1.0 ? 1.0 : progress);
            if (IsWindowVisible(m_hwnd)) {
                renderLayered();
            }
        }
    }

    void showDebugInfo(const std::string& info) {
        m_debug1.clear();
        m_debug2.clear();
        size_t pos = info.find('\n');
        if (pos == std::string::npos) {
            m_debug1 = info;
        } else {
            m_debug1 = info.substr(0, pos);
            size_t pos2 = info.find('\n', pos + 1);
            m_debug2 = (pos2 == std::string::npos)
                ? info.substr(pos + 1)
                : info.substr(pos + 1, pos2 - pos - 1);
        }
        if (IsWindowVisible(m_hwnd)) {
            renderLayered();
        }
    }

    void destroy() {
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
            m_hwnd = nullptr;
        }
    }

private:
    void buildButtons() {
        const char* titles[] = {
            "Play/Pause", "-5s", "+5s", "Seek 0", "Seek End", "Open", "Close",
            "Replay", "Reopen", "Reload", "Speed", "Volume", "Debug"
        };
        m_buttons.clear();
        for (const char* t : titles) {
            ButtonItem item;
            item.title = t;
            item.onClick = [this, s = std::string(t)]() { dispatchButton(s); };
            m_buttons.push_back(std::move(item));
        }
    }

    void dispatchButton(const std::string& title) {
        if (title == "Play/Pause" && onPlayPauseTapped) onPlayPauseTapped();
        else if (title == "-5s" && onSeekBackwardTapped) onSeekBackwardTapped();
        else if (title == "+5s" && onSeekForwardTapped) onSeekForwardTapped();
        else if (title == "Seek 0" && onSeekZeroTapped) onSeekZeroTapped();
        else if (title == "Seek End" && onSeekEndTapped) onSeekEndTapped();
        else if (title == "Open" && onOpenTapped) onOpenTapped();
        else if (title == "Close" && onCloseTapped) onCloseTapped();
        else if (title == "Replay" && onReplayTapped) onReplayTapped();
        else if (title == "Reopen" && onReopenTapped) onReopenTapped();
        else if (title == "Reload" && onReloadTapped) onReloadTapped();
        else if (title == "Speed" && onSpeedTapped) onSpeedTapped();
        else if (title == "Volume" && onVolumeTapped) onVolumeTapped();
        else if (title == "Debug" && onDebugTapped) onDebugTapped();
    }

    void layoutButtons(int totalWidth, int /*totalHeight*/) {
        int padding = 24;
        int spacingX = 8;
        int btnW = 76;
        int btnH = 24;
        int spacingY = 6;
        int startY = 38;

        m_progressRect = { padding, 10, totalWidth - padding, 28 };

        for (size_t i = 0; i < m_buttons.size(); ++i) {
            int row = static_cast<int>(i / 7);
            int col = static_cast<int>(i % 7);
            int x = padding + col * (btnW + spacingX);
            int y = startY + row * (btnH + spacingY);
            m_buttons[i].rect = { x, y, x + btnW, y + btnH };
        }
    }

    void renderLayered() {
        if (!m_hwnd || m_width <= 0 || m_height <= 0) {
            return;
        }

        HDC screenDc = GetDC(nullptr);
        HDC memDc = CreateCompatibleDC(screenDc);

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = m_width;
        bmi.bmiHeader.biHeight = -m_height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ oldBmp = SelectObject(memDc, dib);

        Gdiplus::Graphics g(memDc);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        Gdiplus::SolidBrush bgBrush(Gdiplus::Color(200, 0, 0, 0));
        g.FillRectangle(&bgBrush, 0, 0, m_width, m_height);

        int barW = m_progressRect.right - m_progressRect.left;
        Gdiplus::SolidBrush trackBrush(Gdiplus::Color(120, 255, 255, 255));
        Gdiplus::SolidBrush fillBrush(Gdiplus::Color(230, 64, 158, 255));
        g.FillRectangle(&trackBrush, m_progressRect.left, m_progressRect.top + 6, barW, 6);
        g.FillRectangle(&fillBrush, m_progressRect.left, m_progressRect.top + 6, static_cast<int>(barW * m_progress), 6);

        Gdiplus::Font font(L"MicrosoftYaHei", REAL(8.0f));
        Gdiplus::SolidBrush btnBg(Gdiplus::Color(60, 255, 255, 255));
        Gdiplus::Pen btnBorder(Gdiplus::Color(210, 255, 255, 255), 1.0f);
        Gdiplus::SolidBrush textBrush(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        for (const auto& b : m_buttons) {
            int bw = b.rect.right - b.rect.left;
            int bh = b.rect.bottom - b.rect.top;
            g.FillRectangle(&btnBg, b.rect.left, b.rect.top, bw, bh);
            g.DrawRectangle(&btnBorder, b.rect.left, b.rect.top, bw, bh);

            std::wstring wt(b.title.begin(), b.title.end());
            Gdiplus::RectF rf(static_cast<float>(b.rect.left), static_cast<float>(b.rect.top),
                static_cast<float>(bw), static_cast<float>(bh));
            g.DrawString(wt.c_str(), -1, &font, rf, &sf, &textBrush);
        }

        Gdiplus::Font dbgFont(L"MicrosoftYaHei", REAL(8.0f));
        if (!m_debug1.empty()) {
            std::wstring w1(m_debug1.begin(), m_debug1.end());
            g.DrawString(w1.c_str(), (INT)w1.length(), &dbgFont, Gdiplus::PointF(24.0f, 96.0f), &textBrush);
        }
        if (!m_debug2.empty()) {
            std::wstring w2(m_debug2.begin(), m_debug2.end());
            g.DrawString(w2.c_str(), (INT)w2.length(), &dbgFont, Gdiplus::PointF(24.0f, 114.0f), &textBrush);
        }

        POINT ptSrc{ 0, 0 };
        SIZE sizeWnd{ m_width, m_height };
        BLENDFUNCTION blend{};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(m_hwnd, screenDc, nullptr, &sizeWnd, memDc, &ptSrc, 0, &blend, ULW_ALPHA);

        SelectObject(memDc, oldBmp);
        DeleteObject(dib);
        DeleteDC(memDc);
        ReleaseDC(nullptr, screenDc);
    }

    double calcProgressFromX(int x) const {
        int w = m_progressRect.right - m_progressRect.left;
        if (w <= 0) return 0.0;
        double p = static_cast<double>(x - m_progressRect.left) / static_cast<double>(w);
        return p < 0.0 ? 0.0 : (p > 1.0 ? 1.0 : p);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        PlayerControlView* self = reinterpret_cast<PlayerControlView*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcA(hwnd, msg, wParam, lParam);
        }
        if (!self) {
            return DefWindowProcA(hwnd, msg, wParam, lParam);
        }

        switch (msg) {
            case WM_MOUSEMOVE: {
                    if (!self->m_trackingMouse) {
                        TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
                        if (TrackMouseEvent(&tme)) {
                            self->m_trackingMouse = true;
                        }
                    }
                    if (self->m_isTracking) {
                        self->m_progress = self->calcProgressFromX(GET_X_LPARAM(lParam));
                        self->renderLayered();
                        if (self->onSeekChanged) self->onSeekChanged(self->m_progress, true);
                    }
                    return 0;
                }
            case WM_MOUSELEAVE: {
                    self->m_trackingMouse = false;
                    if (!self->isOwnerActive()) {
                        self->show(false);
                        return 0;
                    }
                    POINT pt{};
                    if (GetCursorPos(&pt)) {
                        RECT ownerRect{};
                        if (!self->m_ownerHwnd || !GetWindowRect(self->m_ownerHwnd, &ownerRect) || !PtInRect(&ownerRect, pt)) {
                            self->show(false);
                        }
                    }
                    return 0;
                }
            case WM_LBUTTONDOWN: {
                    POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                    if (PtInRect(&self->m_progressRect, pt)) {
                        self->m_isTracking = true;
                        SetCapture(hwnd);
                        self->m_progress = self->calcProgressFromX(pt.x);
                        self->renderLayered();
                        if (self->onSeekChanged) self->onSeekChanged(self->m_progress, true);
                        return 0;
                    }
                    for (const auto& b : self->m_buttons) {
                        if (PtInRect(&b.rect, pt)) {
                            if (b.onClick) b.onClick();
                            return 0;
                        }
                    }
                    return 0;
                }
            case WM_LBUTTONUP: {
                    if (self->m_isTracking) {
                        self->m_isTracking = false;
                        ReleaseCapture();
                        self->m_progress = self->calcProgressFromX(GET_X_LPARAM(lParam));
                        self->renderLayered();
                        if (self->onSeekChanged) self->onSeekChanged(self->m_progress, false);
                    }
                    return 0;
                }
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

private:
    HWND m_ownerHwnd = nullptr;
    HWND m_hwnd = nullptr;
    int m_width = 0;
    int m_height = 0;
    double m_progress = 0.0;
    bool m_isTracking = false;
    bool m_trackingMouse = false;
    RECT m_progressRect{ 0, 0, 0, 0 };
    std::vector<ButtonItem> m_buttons;
    std::string m_debug1;
    std::string m_debug2;
};