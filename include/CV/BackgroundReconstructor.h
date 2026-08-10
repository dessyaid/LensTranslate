#pragma once 
#include <opencv2/opencv.hpp>

class BackgroundReconstructor {
public:


static void ProcessFrame(const cv::Mat& inputFrame, cv::Mat& outMask, cv::Mat& outCleanBackground);
};