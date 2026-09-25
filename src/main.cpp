#include <windows.h>
#include <iostream>
#include <memory>
#include <chrono>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>

#include "UI/OverlayWindow.h"
#include "Capture/DXGICapturer.h"
#include "UI/TextureUtils.h"
#include "CV/BackgroundReconstructor.h"
#include "CV/TesseractDetector.h"
#include "CV/BackgroundReconstructor.h"
#include "CV/TesseractDetector.h"
#include "CV/TextMaskGeneration.h"

#if defined(__GNUC__)
__attribute__((force_align_arg_pointer))
#endif
int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {

    //Screen XY
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);

    OverlayWindow window;
    if (!window.Initialize(hInstance, screenWidth, screenHeight)) {
        std::cerr << "[Failed] to initialize Overlay Window!" << std::endl;
        return -1;
    }

    DXGICapturer capturer;
        if (!capturer.Initialize(window.GetDevice())) {
            std::cerr << "[Failed] to initialize DXGI Capturer!" << std::endl;
            return -1;
        }
        
        cv::Mat currentFrame;
        //OCR
        ID3D11ShaderResourceView* screenTextureSRV = nullptr;
        int texWidth = 0, texHeight = 0;
        //Binary
        ID3D11ShaderResourceView* maskTextureSRV = nullptr;
        int maskWidth = 0, maskHeight = 0;
        //Reconstructor
        ID3D11ShaderResourceView* cleanTextureSRV = nullptr;
        int cleanWidth = 0, cleanHeight = 0;

        ImVec2 capturePos(100, 100);
        ImVec2 captureSize(400, 200);
        
    // English test
    std::unique_ptr<ITextDetector> textDetector = std::make_unique<TesseractDetector>("D:/another/LensTranslate/build/Debug/tessdata", "eng");


    std::mutex ocrMutex;
    std::condition_variable ocrCV;
    
    cv::Mat latestOcrFrame;
    cv::Mat previousValidationFrame;
    cv::Mat previousMotionFrame;
    std::vector<TextRegion> latestTextRegions;

    int stableFrameCount = 0;

    constexpr int REQUIRED_STABLE_FRAMES = 2;
    constexpr double MOTION_RATIO_THRESHOLD = 0.05;
    constexpr int PIXEL_DIFF_THRESHOLD = 20;

    bool hasNewOcrFrame = false;
    std::atomic<bool> ocrRunning = true;

    std::uint64_t ocrGeneration = 0;
    std::uint64_t latestFrameGeneration = 0;

    //worker
    std::thread ocrThread([&]() {
        while (ocrRunning) {
            cv::Mat frame;
            std::uint64_t frameGeneration;

            {
                std::unique_lock<std::mutex> lock(ocrMutex);

                ocrCV.wait(lock, [&]() {
                    return hasNewOcrFrame || !ocrRunning;
                });

                if (!ocrRunning)
                break;

                frame = latestOcrFrame.clone();
                frameGeneration = latestFrameGeneration;

                hasNewOcrFrame = false;
            }

            if (frame.empty())
            continue;

            std::vector<TextRegion> regions = textDetector->DetectText(frame);
            {
                std::lock_guard<std::mutex> lock(ocrMutex);

                if (frameGeneration == ocrGeneration) {
                    latestTextRegions = std::move(regions);
                }
            }
        }
    });

        //Main
        while (window.Update()) {

            window.BeginFrame();
            
            //UI

            ImGui::SetNextWindowPos(capturePos, ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(captureSize, ImGuiCond_FirstUseEver);

            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.2f));

            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.0f, 0.0f, 1.0f));

            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);

            ImGui::Begin("Lens", nullptr, ImGuiWindowFlags_NoSavedSettings);

            ImGui::Dummy(ImVec2(200.0f, 100.0f));

            //Remove Frame On Move
            capturePos = ImGui::GetWindowPos();
            captureSize = ImGui::GetWindowSize();

            static ImVec2 previousCapturePos = capturePos;
            static ImVec2 previousCaptureSize = captureSize;

            bool lensChanged = 
            std::abs(capturePos.x - previousCapturePos.x) > 0.1f ||
            std::abs(capturePos.y - previousCapturePos.y) > 0.1f ||
            std::abs(captureSize.x - previousCaptureSize.x) > 0.1f ||
            std::abs(captureSize.y - previousCaptureSize.y) > 0.1f;

            bool lensMoving = lensChanged;

            if (lensChanged) {
                std::lock_guard<std::mutex> lock(ocrMutex);

                latestTextRegions.clear();

                ++ocrGeneration;
            }

            previousCapturePos = capturePos;
            previousCaptureSize = captureSize;

            ImGui::End();

            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);

            //Screen Capture

            if(capturer.AcquireNextFrame(currentFrame)) {

                int rectX = std::max(0, static_cast<int>(capturePos.x));
                int rectY = std::max(0, static_cast<int>(capturePos.y));
                int rectW = std::min(static_cast<int>(captureSize.x), currentFrame.cols - rectX);
                int rectH = std::min(static_cast<int>(captureSize.y), currentFrame.rows - rectY);

                if (rectW > 0 && rectH > 0 && !currentFrame.empty()) {
                    cv::Rect roi(rectX, rectY, rectW, rectH);
                        
                    cv::Mat croppedFrame = currentFrame(roi).clone();

                    cv::Mat grayFrame;

                    if (croppedFrame.channels() == 4) {
                        cv::cvtColor(croppedFrame, grayFrame, cv::COLOR_BGRA2GRAY);
                    } else {
                        cv::cvtColor(croppedFrame, grayFrame, cv::COLOR_BGR2GRAY);
                    }

                    cv::Mat smallFrame;

                    cv::resize(grayFrame, smallFrame, cv::Size(), 0.25, 0.25, cv::INTER_AREA);

                    bool sceneMoving = false;

                    if (!previousMotionFrame.empty() && previousMotionFrame.size() == smallFrame.size()) {
                        cv::Mat diff;
                        
                        cv::absdiff(previousMotionFrame, smallFrame, diff);

                        cv::threshold(diff, diff, PIXEL_DIFF_THRESHOLD, 255, cv::THRESH_BINARY);

                        double changedRatio =
                            static_cast<double>(cv::countNonZero(diff)) / static_cast<double>(diff.total());

                        if (changedRatio > MOTION_RATIO_THRESHOLD) {
                            sceneMoving = true;
                        }
                    }

                    smallFrame.copyTo(previousMotionFrame);

                    if (sceneMoving) {
                        stableFrameCount = 0;

                        {
                            std::lock_guard<std::mutex> lock(ocrMutex);

                            latestTextRegions.clear();

                            hasNewOcrFrame = false;

                            ++ocrGeneration;
                        }
                    } else {
                        ++stableFrameCount;
                    }
                    
                    bool sceneStable = stableFrameCount >= REQUIRED_STABLE_FRAMES;

                    if (!lensMoving && sceneStable) {
                        {
                            std::lock_guard<std::mutex> lock(ocrMutex);

                            latestOcrFrame = croppedFrame.clone();

                            latestFrameGeneration = ocrGeneration;

                            hasNewOcrFrame = true;

                        }

                        ocrCV.notify_one();
                    }

                    std::vector<TextRegion> textRegions;

                    {
                        std::lock_guard<std::mutex> lock(ocrMutex);
                        textRegions = latestTextRegions;
                    }
                    
                    bool textRegionChanged = false;

                    if (!sceneMoving &&
                        !previousValidationFrame.empty() &&
                        previousValidationFrame.size() == croppedFrame.size()) {
                            
                        for (const auto& region : textRegions) {

                            const cv::Rect& box = region.box;
                            cv::Rect safeBox = box & cv::Rect(0,0, croppedFrame.cols, croppedFrame.rows);
                            
                            if (safeBox.width <= 0 || safeBox.height <= 0 ) {
                                
                                continue;

                            }
                            
                            cv::Mat oldRegion = previousValidationFrame(safeBox);

                            cv::Mat newRegion = croppedFrame(safeBox);

                            cv::Mat diff;

                            cv::absdiff(oldRegion, newRegion, diff);

                            cv::Scalar meanDiff = cv::mean(diff);

                            double difference = (meanDiff[0] +meanDiff[1] +meanDiff[2]) / 3.0f;

                            if (difference >15.0) {
                                textRegionChanged = true;
                                break;
                            }
                        }

                    }

                    if (textRegionChanged) {
                        {
                            std::lock_guard<std::mutex> lock(ocrMutex);
    
                            latestTextRegions.clear();
    
                            ++ocrGeneration;
                        }

                        textRegions.clear();
                    }

                    std::vector<cv::Rect> textBoxes;

                    textBoxes.reserve(textRegions.size());

                    for (const auto& region : textRegions) {
                        textBoxes.push_back(region.box);
                    }

                    cv::Mat textMask = TextMaskGenerator::GenerateMask(croppedFrame, textBoxes);
                    
                    cv::Mat cleanBackground;

                    if (!textMask.empty() && cv::countNonZero(textMask) > 0) {
                        BackgroundReconstructor::ProcessFrame(croppedFrame, textMask, cleanBackground, InpaintMethod::Telea);
                    } else {
                        if (croppedFrame.channels() == 4) {
                            cv::cvtColor(croppedFrame, cleanBackground, cv::COLOR_BGRA2BGR);
                        } else {
                            cleanBackground = croppedFrame.clone();
                        }
                    }

                    cv::Mat maskPreview;

                    if (!textMask.empty()) {
                        cv::cvtColor(textMask, maskPreview, cv::COLOR_GRAY2BGRA);

                        TextureUtils::LoadTextureFromMat(window.GetDevice(), maskPreview, &maskTextureSRV, maskWidth, maskHeight);
                    }

                    if (!cleanBackground.empty()) {
                        
                        TextureUtils::LoadTextureFromMat(window.GetDevice(), cleanBackground, &cleanTextureSRV, cleanWidth, cleanHeight);
                    }

                    croppedFrame.copyTo(previousValidationFrame);

                    for (const auto& box : textBoxes) {
                        cv::Rect safeBox = box & cv::Rect(0,0, croppedFrame.cols, croppedFrame.rows);
                            
                        if (safeBox.width > 0 && safeBox.height > 0 ) {
                            cv::rectangle(croppedFrame, box, cv::Scalar(0, 255, 0, 255), 2);
                        }
                                
                    }
                

                    TextureUtils::LoadTextureFromMat(window.GetDevice(), croppedFrame, &screenTextureSRV, texWidth, texHeight);
                    // cv::Mat textMask, cleanBackground;
                        
                    // //Reconstructor test
                    // BackgroundReconstructor::ProcessFrame(croppedFrame, textMask, cleanBackground);
                    // TextureUtils::LoadTextureFromMat(window.GetDevice(), cleanBackground, &screenTextureSRV, texWidth, texHeight);
                    }
                }
        
        ImGui::Begin("Translator Panel", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("OCR");
        
        std::vector<TextRegion> displayRegions;
        {
            std::lock_guard<std::mutex> lock(ocrMutex);

            displayRegions = latestTextRegions;
        }

        ImGui::Separator();

        ImGui::Text("Detected text:");

        if (displayRegions.empty()) {

            ImGui::TextDisabled("No text detected");
        } else {

            for (const auto& region : displayRegions) {

                ImGui::Text("%s [%.1f%%]", region.text.c_str(), region.confidence);
            }
        }
        
        //test screen
        if (screenTextureSRV) {
            ImGui::Text("Source Frame: %d x %d px", texWidth, texHeight);

            ImGui::Image ((void*)screenTextureSRV, ImVec2(static_cast<float>(texWidth), static_cast<float>(texHeight)));

        } else {
            ImGui::Text("Waiting for display texture...");
        }

        //mask
        if (maskTextureSRV) {
            ImGui::Separator();

            ImGui::Text("Binary Text Mask");

            ImGui::Image((void*)maskTextureSRV, ImVec2(static_cast<float>(maskWidth), static_cast<float>(maskHeight)));
        }

        //Background
        if (cleanTextureSRV) {
            ImGui::Separator();

            ImGui::Text("Reconstructed Background - Telea");

            ImGui::Image((void*)cleanTextureSRV, ImVec2(static_cast<float>(cleanWidth), static_cast<float>(cleanHeight)));
        }

        ImGui::End();

        window.EndFrame();
    }

    ocrRunning = false;
    ocrCV.notify_all();

    if (ocrThread.joinable()) {
        ocrThread.join();
    }

    if (screenTextureSRV) {
        screenTextureSRV->Release();
    }

    if (maskTextureSRV) {
        maskTextureSRV->Release();
    }

    return 0;
}
