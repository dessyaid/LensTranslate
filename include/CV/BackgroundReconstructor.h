#pragma once 
#include <opencv2/opencv.hpp>

enum class InpaintMethod {
    Telea, NavierStokes
};

class BackgroundReconstructor {
public:
    static void ProcessFrame(const cv::Mat& inputFrame, const cv::Mat& textMask, cv::Mat& outCleanBackground, InpaintMethod method = InpaintMethod::Telea);

};