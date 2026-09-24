#pragma once

#include <opencv2/opencv.hpp>
#include <vector>

class TextMaskGenerator {
public:
    static cv::Mat GenerateMask(
        const cv::Mat& frame,
        const std::vector<cv::Rect>& textRegions
    );
};