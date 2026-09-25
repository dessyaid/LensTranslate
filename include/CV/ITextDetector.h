#pragma once

#include <opencv2/opencv.hpp>
#include <vector>
#include <string>

struct TextRegion {
    cv::Rect box;
    std::string text;
    float confidence = 0.0f;
};

class ITextDetector {
public:
    virtual ~ITextDetector() = default;

    virtual std::vector<TextRegion> DetectText(const cv::Mat& image) = 0;
};
