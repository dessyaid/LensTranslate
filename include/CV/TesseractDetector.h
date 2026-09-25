#pragma once

#include "CV/ITextDetector.h"
#include <tesseract/baseapi.h>
#include <string>

class TesseractDetector : public ITextDetector {
public:
    TesseractDetector(const std::string& tessdataPath, const std::string& language = "eng");
    ~TesseractDetector() override;

    std::vector<TextRegion> DetectText(const cv::Mat& image) override;

    private:
    tesseract::TessBaseAPI* m_tessApi;
};
