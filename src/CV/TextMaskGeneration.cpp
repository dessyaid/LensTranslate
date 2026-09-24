#include "CV/TextMaskGeneration.h"


cv::Mat TextMaskGenerator::GenerateMask(
    const cv::Mat& frame,
    const std::vector<cv::Rect>& textRegions)
    {
        if (frame.empty()) {
            return {};
        }

        // 0 - theme, 255 - text
        cv::Mat mask = cv::Mat::zeros(frame.size(), CV_8UC1);

        const cv::Rect frameBounds(0, 0, frame.cols, frame.rows);

        for (const auto& region : textRegions) {

            cv::Rect safeRegion = region & frameBounds;

            if (safeRegion.width <= 0 || safeRegion.height <= 0) {
                continue;
            }

            cv::Mat roi = frame(safeRegion);

            cv::Mat gray;

            if (roi.channels() == 4) {
                cv::cvtColor(roi, gray, cv::COLOR_BGRA2GRAY);
            }
            else if (roi.channels() == 3) {
                cv::cvtColor(roi, gray, cv::COLOR_BGR2GRAY);
            } else {
                gray = roi.clone();
            }

            //Calc which lower black or white
            cv::Mat binary;

            cv::threshold(gray, binary, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);

            int whitePixels = cv::countNonZero(binary);
            int totalPixels = static_cast<int>(binary.total());

            if (whitePixels > totalPixels / 2) {
                cv::bitwise_not(binary, binary);
            }

            //Bigger mask
            cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3,3));

            cv::dilate(binary,binary, kernel, cv::Point(-1,-1), 1);

            cv::Mat destination = mask(safeRegion);

            cv::bitwise_or(destination, binary, destination);
        }

        return mask;

    }