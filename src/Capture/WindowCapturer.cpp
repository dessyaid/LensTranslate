#include "Capture/WindowCapturer.h"

#include <algorithm>


namespace {

    struct EnumWindowsContext {
        std::vector<CapturableWindow>* windows = nullptr;
        HWND excludedWindow = nullptr;
    };

    std::string WideToUtf8(const std::wstring& value) {

        if (value.empty()) {
            return {};
        }

        int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
            nullptr, 0, nullptr, nullptr);
        
        if (sizeNeeded <= 0) {
            return {};
        }

        std::string result(sizeNeeded, '\0');

        WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
            result.data(), sizeNeeded, nullptr, nullptr);

        return result;
    }

    BOOL CALLBACK EnumWindowsCallback(HWND hwnd, LPARAM lparam) {

        auto* context = reinterpret_cast<EnumWindowsContext*>(lparam);

        if (!context || !context->windows) {
            return TRUE;
        }

        // Hide itself
        if (hwnd == context->excludedWindow) {
            return TRUE;
        }

        // Visible windows
        if (!IsWindowVisible(hwnd)) {
            return TRUE;
        }

        // Ignore minimized
        if (IsIconic(hwnd)) {
            return TRUE;
        }

        LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);

        // Ignore tool
        if (exStyle & WS_EX_TOOLWINDOW) {
            return TRUE;
        }

        int titleLength = GetWindowTextLengthW(hwnd);

        if (titleLength <= 0) {
            return TRUE;
        }

        std::wstring wideTitle(static_cast<size_t>(titleLength + 1), L'\0');

        int copied = GetWindowTextW(hwnd, wideTitle.data(), titleLength + 1);

        if (copied <= 0) {
            return TRUE;
        }

        wideTitle.resize(copied);

        std::string title = WideToUtf8(wideTitle);

        if(title.empty()) {
            return TRUE;
        }

        context->windows->push_back({hwnd, title});
        return TRUE;
        
    } // Names
}


bool WindowCapturer::SetTargetWindow(HWND hwnd) {

    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }

    m_targetWindow = hwnd;

    return true;
}


void WindowCapturer::ClearTarget() {
    m_targetWindow = nullptr;
}


bool WindowCapturer::IsTargetValid() const {

    return m_targetWindow != nullptr && IsWindow(m_targetWindow) && IsWindowVisible(m_targetWindow) && !IsIconic(m_targetWindow);
}


bool WindowCapturer::GetClientScreenRect(RECT& outRect) const {

    if (!IsTargetValid()) {
        return false;
    }

    RECT clientRect{};

    if(!GetClientRect(m_targetWindow, &clientRect)) {
        return false;
    }

    POINT topLeft {
        clientRect.left, clientRect.top
    };

    POINT bottomRight {
        clientRect.right, clientRect.bottom
    };

    if (!ClientToScreen(m_targetWindow, &topLeft)) {
        return false;
    }

    if (!ClientToScreen(m_targetWindow, &bottomRight)) {
        return false;
    }

    outRect.left = topLeft.x;
    outRect.top = topLeft.y;

    outRect.right = bottomRight.x;
    outRect.bottom = bottomRight.y;

    return true;
}


bool WindowCapturer::Capture(cv::Mat& outFrame) const {
    
    if (!IsTargetValid()) {

        outFrame.release();
        
        return false;
    }

    RECT clientRect{};

    if (!GetClientRect(m_targetWindow, &clientRect)) {

        outFrame.release();

        return false;
    }

    int width = clientRect.right - clientRect.left;
    int height = clientRect.bottom - clientRect.top;

    if (width <= 0 || height <= 0) {

        outFrame.release();

        return false;
    }

    HDC windowDC = GetDC(m_targetWindow);

    if (!windowDC) {

        outFrame.release();

        return false;
    }

    HDC memoryDC = CreateCompatibleDC(windowDC);

    if (!memoryDC) {

        ReleaseDC(m_targetWindow, windowDC);

        outFrame.release();

        return false;
    }

    BITMAPINFO bitmapInfo{};

    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);

    bitmapInfo.bmiHeader.biWidth = width;

    bitmapInfo.bmiHeader.biHeight = -height;

    bitmapInfo.bmiHeader.biPlanes = 1;

    bitmapInfo.bmiHeader.biBitCount = 32;

    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void* bitmapData = nullptr;

    HBITMAP bitmap = CreateDIBSection(windowDC, &bitmapInfo, DIB_RGB_COLORS, &bitmapData, nullptr, 0);

    if (!bitmap || !bitmapData) {

        DeleteDC(memoryDC);

        ReleaseDC(m_targetWindow, windowDC);

        outFrame.release();

        return false;
    }

    HGDIOBJ oldObject = SelectObject(memoryDC, bitmap);

    constexpr UINT PW_RENDERFULLCONTENT_FLAG = 0x00000002;


    // Render itself
    BOOL captured = PrintWindow(m_targetWindow, memoryDC, PW_CLIENTONLY | PW_RENDERFULLCONTENT_FLAG);

    // Fallback
    if (!captured) {

        captured = BitBlt(memoryDC, 0, 0, width, height, windowDC, 0, 0, SRCCOPY | CAPTUREBLT);
    
    }

    if (captured) {

        cv::Mat temp(height, width, CV_8UC4, bitmapData, width * 4);

        temp.copyTo(outFrame);

    } else {
        outFrame.release();
    }

    SelectObject(memoryDC, oldObject);

    DeleteObject(bitmap);
    DeleteDC(memoryDC);

    ReleaseDC(m_targetWindow, windowDC);

    return captured != FALSE;
}


std::vector<CapturableWindow>WindowCapturer::EnumeratedWindows(HWND excludedWindow) {

    std::vector<CapturableWindow> windows;

    EnumWindowsContext context;
    
    context.windows = &windows;
    context.excludedWindow = excludedWindow;

    EnumWindows(EnumWindowsCallback, reinterpret_cast<LPARAM>(&context));

    std::sort(windows.begin(), windows.end(), [](const CapturableWindow& a, const CapturableWindow& b) {

        return a.title < b.title;
    });

    return windows;
}