#pragma once
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>
#include <string>
#include <sstream>
#include <gdiplus.h>
#include "win_utils.h"

#pragma comment(lib, "gdiplus.lib")

using namespace NAMESPACE_RIME;
using namespace Gdiplus;

class GdiWindow {
public:
    GdiWindow() {
    }

    ~GdiWindow() {
        cleanup();
    }

    bool init(const char* title, int width, int height) {
        // Create window
        HINSTANCE hInstance = GetModuleHandle(nullptr);
        WNDCLASSEXA wc = { sizeof(WNDCLASSEXA) };
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "GdiWindow";
        RegisterClassExA(&wc);

        RECT rect = { 0, 0, width, height };
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

        DWORD dwExStyle = 0;
        m_hwnd = CreateWindowExA(dwExStyle, "GdiWindow", title,
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            200, 200, rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, hInstance, this
        );
        if (!m_hwnd) {
            return false;
        }

        SetWindowLongPtrA(m_hwnd, GWLP_USERDATA, (LONG_PTR)(this));
        updateDIBSection(width, height); // Create DIB section

        return true;
    }

    void resize(int w, int h) {
        if (!m_hwnd) {
            return;
        }

        RECT rect = { 0, 0, w, h };
        DWORD style = (DWORD)GetWindowLongPtrA(m_hwnd, GWL_STYLE);
        DWORD exStyle = (DWORD)GetWindowLongPtrA(m_hwnd, GWL_EXSTYLE);
        AdjustWindowRectEx(&rect, style, FALSE, exStyle);

        SetWindowPos(m_hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
            SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);

        updateDIBSection(w, h);
    }

    void setText(const char* text = nullptr) {
        if (text) {
            m_currentText = text;
        } else {
            m_currentText.clear();
        }

        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    // BGRA32
    void renderFrame(const RmVideoFrame& video_frame) {
        if (!video_frame.buffer() || !m_hwnd) {
            return;
        }

        int frame_w = video_frame.width();
        int frame_h = video_frame.height();

        if (frame_w != m_frame_width || frame_h != m_frame_height) {
            updateDIBSection(frame_w, frame_h);
        }

        // Copy pixel data into DIB
        if (m_pBits) {
            const uint8_t* src = static_cast<const uint8_t*>(video_frame.buffer());
            int src_linesize = video_frame.linesize(0);
            int dst_linesize = frame_w * 4;

            if (src_linesize == dst_linesize) {
                memcpy(m_pBits, src, (size_t)frame_h * dst_linesize);
            } else {
                for (int i = 0; i < frame_h; ++i) {
                    memcpy(static_cast<uint8_t*>(m_pBits) + i * dst_linesize, src + i * src_linesize, dst_linesize);
                }
            }
        }

        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    LUID getD3D11DeviceLUID() { return { 0, 0 }; };
    bool isD3D11Renderer() { return false; };

    std::string winName() { return "GdiWindow"; }
    HWND getHWND() const { return m_hwnd; }
    void setWinTitle(const char* title) { ::SetWindowTextA(m_hwnd, title); }
    void setEventWatcher(std::function<int(HWND, UINT, WPARAM, LPARAM)> w) { m_eventWatcher = w; }
    void playerDidClosed() {}

private:
    bool updateDIBSection(int width, int height) {
        if (m_frame_width == width && m_frame_height == -height) {
            return true;
        }

        if (m_hBitmap) {
            DeleteObject(m_hBitmap);
            m_hBitmap = nullptr;
        }

        m_frame_width = width;
        m_frame_height = height;

        m_bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        m_bmi.bmiHeader.biWidth = width;
        m_bmi.bmiHeader.biHeight = -height; // Top-down
        m_bmi.bmiHeader.biPlanes = 1;
        m_bmi.bmiHeader.biBitCount = 32;
        m_bmi.bmiHeader.biCompression = BI_RGB;

        HDC hdc = GetDC(m_hwnd);
        m_hBitmap = CreateDIBSection(hdc, &m_bmi, DIB_RGB_COLORS, &m_pBits, nullptr, 0);
        ReleaseDC(m_hwnd, hdc);

        return (m_hBitmap != nullptr && m_pBits != nullptr);
    }

    void onPaint() {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(m_hwnd, &ps);

        RECT clientRect;
        GetClientRect(m_hwnd, &clientRect);
        int clientWidth = clientRect.right - clientRect.left;
        int clientHeight = clientRect.bottom - clientRect.top;

        if (clientWidth > 0 && clientHeight > 0) {
            HDC memDc = CreateCompatibleDC(hdc);
            HBITMAP hCompatBmp = CreateCompatibleBitmap(hdc, clientWidth, clientHeight);
            HBITMAP oldCompatBmp = (HBITMAP)SelectObject(memDc, hCompatBmp);

            HBRUSH blackBrush = (HBRUSH)GetStockObject(BLACK_BRUSH);
            RECT memRect = { 0, 0, clientWidth, clientHeight };
            FillRect(memDc, &memRect, blackBrush);
            
            // Draw video frame
            if (m_hBitmap && m_pBits && m_frame_width > 0 && m_frame_height > 0) {
                HDC srcDc = CreateCompatibleDC(hdc);
                HBITMAP oldBmp = (HBITMAP)SelectObject(srcDc, m_hBitmap);

                // Keep Aspect Ratio
                int drawWidth = clientWidth;
                int drawHeight = clientHeight;
                int drawX = 0;
                int drawY = 0;

                double windowAspect = (double)clientWidth / clientHeight;
                double frameAspect = (double)m_frame_width / m_frame_height;

                if (windowAspect > frameAspect) {
                    drawHeight = clientHeight;
                    drawWidth = (int)(clientHeight * frameAspect);
                    drawX = (clientWidth - drawWidth) / 2;
                } else {
                    drawWidth = clientWidth;
                    drawHeight = (int)(clientWidth / frameAspect);
                    drawY = (clientHeight - drawHeight) / 2;
                }

                SetStretchBltMode(memDc, HALFTONE);
                SetBrushOrgEx(memDc, 0, 0, nullptr);

                StretchBlt( memDc,drawX, drawY, drawWidth, drawHeight,
                    srcDc, 0, 0, m_frame_width, m_frame_height,SRCCOPY);

                SelectObject(srcDc, oldBmp);
                DeleteDC(srcDc);
            }

            // Draw text
            if (!m_currentText.empty()) {
                Graphics graphics(memDc);
                graphics.SetSmoothingMode(SmoothingModeAntiAlias);
                graphics.SetTextRenderingHint(TextRenderingHintAntiAlias);

                int wlen = MultiByteToWideChar(CP_ACP, 0, m_currentText.c_str(), -1, nullptr, 0);
                if (wlen > 0) {
                    std::vector<wchar_t> wtext(wlen);
                    MultiByteToWideChar(CP_ACP, 0, m_currentText.c_str(), -1, wtext.data(), wlen);

                    FontFamily fontFamily(L"Microsoft YaHei");
                    Gdiplus::Font font(&fontFamily, 14.0f, FontStyleBold, UnitPixel);
                    SolidBrush brush(0xFFFFFFFF);

                    std::wstring fullStr(wtext.data());
                    std::wstringstream wss(fullStr);
                    std::wstring line;
                    float startX = 10.0f;
                    float startY = 30.0f;
                    float lineHeight = 22.0f;

                    while (std::getline(wss, line)) {
                        if (!line.empty()) {
                            PointF pointF(startX, startY);
                            graphics.DrawString(line.c_str(), -1, &font, pointF, &brush);
                        }
                        startY += lineHeight;
                    }
                }
            }

            // BitBlt once
            BitBlt(hdc, 0, 0, clientWidth, clientHeight, memDc, 0, 0, SRCCOPY);

            SelectObject(memDc, oldCompatBmp);
            DeleteObject(hCompatBmp);
            DeleteDC(memDc);
        }

        EndPaint(m_hwnd, &ps);
    }

    void cleanup() {
        if (m_hBitmap) {
            DeleteObject(m_hBitmap);
            m_hBitmap = nullptr;
            m_pBits = nullptr;
        }
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
            m_hwnd = nullptr;
        }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        GdiWindow* win = (GdiWindow*)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
        if (win) {
            if (msg == WM_PAINT) {
                win->onPaint();
                return 0;
            }

            if (win->m_eventWatcher
                && win->m_eventWatcher(hwnd, msg, wParam, lParam) == 0) {
                return 0;
            }
        }

        if (msg == WM_ERASEBKGND) {
            return 1;
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

private:
    HWND m_hwnd = nullptr;
    int m_frame_width = 0;
    int m_frame_height = 0;
    std::string m_currentText;

    HBITMAP m_hBitmap = nullptr;
    BITMAPINFO m_bmi = {};
    void* m_pBits = nullptr;

    std::function<int(HWND, UINT, WPARAM, LPARAM)> m_eventWatcher;
};