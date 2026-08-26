#include "CV/TesseractDetector.h"
#include <iostream>

TesseractDetector::TesseractDetector(const std::string& tessdataPath, const std::string& language) {
    m_tessApi = new tesseract::TessBaseAPI();

    if (m_tessApi->Init(tessdataPath.c_str(), language.c_str())) {
        std::cerr << "[TESSERACT ERROR] Could not initialize tesseract.\n";
        std::cerr << "Make sure the folder '" << tessdataPath << "' exists and contains '" << language << ".traineddata'\n";
    }
}

TesseractDetector::~TesseractDetector() {
    m_tessApi->End();
    delete m_tessApi;
}

std::vector<cv::Rect> TesseractDetector::DetectText(const cv::Mat& image) {
    std::vector<cv::Rect> foundRects;
    if (image.empty()) return foundRects;

    // CV pixels to Tesseract
    m_tessApi->SetImage(image.data, image.cols, image.rows, image.channels(), static_cast<int>(image.step));
    
    if (m_tessApi->Recognize(0) != 0) {
        m_tessApi->Clear();
        return foundRects;
    }

    tesseract::ResultIterator* it = m_tessApi->GetIterator();
    tesseract::PageIteratorLevel level = tesseract::RIL_WORD;

    if (it != nullptr) {
        do {
            int left, top, right, bottom;
            if (it->BoundingBox(level, &left, &top, &right, &bottom)) {
                foundRects.emplace_back(cv::Point(left, top), cv::Point(right, bottom));
            }
        } while (it->Next(level));
        delete it;
        
    }
    m_tessApi->Clear();
    return foundRects;
}
