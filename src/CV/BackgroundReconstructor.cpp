#include "CV/BackgroundReconstructor.h"
#include <opencv2/photo.hpp>

void BackgroundReconstructor::ProcessFrame(const cv::Mat& inputFrame, const cv::Mat& textMask, cv::Mat& outCleanBackground, InpaintMethod method) {
    
    if (inputFrame.empty() || textMask.empty()) {

        outCleanBackground.release();
        return;

    } 
    
    // 4 channels convert
    cv::Mat bgrFrame;
    
    if (inputFrame.channels() == 4) {
        cv::cvtColor(inputFrame, bgrFrame, cv::COLOR_BGRA2BGR);
    } 
    else if (inputFrame.channels() == 3) {
        bgrFrame = inputFrame.clone();
    } else {
        cv::cvtColor(inputFrame, bgrFrame, cv::COLOR_GRAY2BGR);
    }

    cv::Mat mask;

    //Convert every in CV_8UC1
    if (textMask.type() != CV_8UC1) {
        textMask.convertTo(mask, CV_8UC1);
    } else {
        mask = textMask;
    }

    int inpaintFlag = method == InpaintMethod::Telea ? cv::INPAINT_TELEA: cv::INPAINT_NS;

    //4 radius
    cv::inpaint(bgrFrame, mask, outCleanBackground, 3.0, inpaintFlag);
}
