#pragma once

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <string>
#include <vector>


struct CapturableWindow {
    HWND hwnd = nullptr;
    std::string title;
};

class WindowCapturer {
public: 
    bool SetTargetWindow(HWND hwnd);

    void ClearTarget();

    bool Capture(cv::Mat& outFrame) const;

    bool GetClientScreenRect(RECT& outRect) const;

    bool IsTargetValid() const;

    HWND GetTargetWindow() const {
        return m_targetWindow;
    }

    static std::vector<CapturableWindow> EnumeratedWindows(HWND excludedWindow = nullptr);

private:
    HWND m_targetWindow = nullptr;
};
