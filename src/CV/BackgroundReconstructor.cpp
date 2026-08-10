#include "CV/BackgroundReconstructor.h"

void BackgroundReconstructor::ProcessFrame(const cv::Mat& inputFrame, cv::Mat& outMask, cv::Mat& outCleanBackground) {
    if (inputFrame.empty()) return;
    
    cv::Mat gray;
    if(inputFrame.channels() == 4) {
        cv::cvtColor(inputFrame, gray, cv::COLOR_BGRA2GRAY);
    } else if (inputFrame.channels() == 3) {
        cv::cvtColor(inputFrame, gray, cv::COLOR_BGRA2GRAY);
    } else {
        gray = inputFrame.clone();
    }

    cv::threshold(gray, outMask, 0, 255, cv::THRESH_BINARY_INV | cv::THRESH_OTSU);

    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
    cv::dilate(outMask, outMask, kernel);

    cv::inpaint(inputFrame, outMask, outCleanBackground, 3.0, cv::INPAINT_TELEA);
}