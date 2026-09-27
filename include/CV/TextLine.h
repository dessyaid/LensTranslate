#pragma once

#include <opencv2/opencv.hpp>
#include <string>

struct TextLine {
    cv::Rect box;

    std::string originalText;
    std::string translatedText;

    float confidence = 0.0f;
};
