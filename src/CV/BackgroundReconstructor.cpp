#include "CV/BackgroundReconstructor.h"

void BackgroundReconstructor::ProcessFrame(const cv::Mat& inputFrame, cv::Mat& outMask, cv::Mat& outCleanBackground) {
    if (inputFrame.empty()) return;
    
    // 4 channels convert
    cv::Mat bgrFrame;
        if (inputFrame.channels() == 4) {
            cv::cvtColor(inputFrame, bgrFrame, cv::COLOR_BGRA2BGR);
        } else {
            bgrFrame = inputFrame.clone();
        }
    
    // temp
    outMask = cv::Mat::zeros(bgrFrame.size(), CV_8UC1);

    // skip inpaint
    outCleanBackground = bgrFrame.clone();

}
