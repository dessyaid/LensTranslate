#pragma once
#include <opencv2/opencv.hpp>
#include <vector>

class ITextDetector {
public:
    virtual ~ITextDetector() = default;

    virtual std::vector<cv::Rect> DetectText(const cv::Mat& image) = 0;
};
