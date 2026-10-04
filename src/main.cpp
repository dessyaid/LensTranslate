#include <windows.h>
#include <iostream>
#include <memory>
#include <chrono>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <unordered_map>

#include "UI/OverlayWindow.h"
#include "Capture/DXGICapturer.h"
#include "UI/TextureUtils.h"
#include "CV/BackgroundReconstructor.h"
#include "CV/TesseractDetector.h"
#include "CV/TextMaskGeneration.h"
#include "CV/TextLineBuilder.h"
#include "Translation/DeepLTranslator.h"
#include "Config/ConfigManager.h"
#include "UI/AdaptiveTextRenderer.h"
#include "Capture/WindowCapturer.h"

#if defined(__GNUC__)
__attribute__((force_align_arg_pointer))
#endif

enum class CaptureMode
{
    DesktopLens,
    ApplicationWindow
};

static bool DecodeNextUtf8(const std::string &text, size_t &index, uint32_t &codepoint)
{

    if (index >= text.size())
    {
        return false;
    }

    unsigned char c = static_cast<unsigned char>(text[index]);

    // ASCII
    if (c < 0x80)
    {
        codepoint = c;
        ++index;
        return true;
    }

    // 2-byte UTF-8
    if ((c & 0xE0) == 0xC0 && index + 1 < text.size())
    {
        codepoint = ((c & 0x1F) << 6) | (static_cast<unsigned char>(text[index + 1]) & 0x3F);

        index += 2;
        return true;
    }

    // 3-byte UTF-8
    if ((c & 0xF0) == 0xE0 && index + 2 < text.size())
    {

        codepoint = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(text[index + 1]) & 0x3F) << 6) |
                    (static_cast<unsigned char>(text[index + 2]) & 0x3F);

        index += 3;
        return true;
    }

    // 4-byte UTF-8
    if ((c & 0xF8) == 0xF0 && index + 3 < text.size())
    {

        codepoint = ((c & 0x07) << 18) |
                    ((static_cast<unsigned char>(text[index + 1]) & 0x3F) << 12) |
                    ((static_cast<unsigned char>(text[index + 2]) & 0x3F) << 6) |
                    (static_cast<unsigned char>(text[index + 3]) & 0x3F);

        index += 4;
        return true;
    }

    ++index;
    return false;
}

static bool IsCyrillic(uint32_t codepoint)
{
    return (codepoint >= 0x0400 && codepoint <= 0x052F) ||
           (codepoint >= 0x2DE0 && codepoint <= 0x2DFF) ||
           (codepoint >= 0xA640 && codepoint <= 0xA69F);
}

static bool ShouldTranslateLine(const TextLine &line)
{
    constexpr float MIN_CONFIDENCE = 55.0f;

    if (line.originalText.empty())
        return false;

    if (line.confidence < MIN_CONFIDENCE)
        return false;

    int latinLetters = 0;
    int cyrillicLetters = 0;

    size_t index = 0;

    while (index < line.originalText.size())
    {
        uint32_t codepoint = 0;

        if (!DecodeNextUtf8(line.originalText, index, codepoint))
            continue;

        if ((codepoint >= 'A' && codepoint <= 'Z') || (codepoint >= 'a' && codepoint <= 'z'))
        {
            ++latinLetters;
        }
        else if (IsCyrillic(codepoint))
        {
            ++cyrillicLetters;
        }
    }

    // Translate only Latin 
    return latinLetters >= 2 && latinLetters > cyrillicLetters;
}


int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    *wcsrchr(exePath, L'\\') = L'\0';
    SetCurrentDirectoryW(exePath);

    // Screen XY
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);

    OverlayWindow window;
    if (!window.Initialize(hInstance, screenWidth, screenHeight))
    {
        std::cerr << "[Failed] to initialize Overlay Window!" << std::endl;
        return -1;
    }

    DXGICapturer desktopCapturer;
    WindowCapturer applicationCapturer;

    bool dxgiInitialized = false;

    // Application Window main mode
    CaptureMode captureMode = CaptureMode::ApplicationWindow;

    // Debug
    bool debugMode = true;

    // Application selector
    std::vector<CapturableWindow> availableWindows;
    int selectedWindowIndex = -1;

    window.SetCaptureExclusion(false);

    cv::Mat currentFrame;
    cv::Mat latestCleanBackground;
    // OCR
    ID3D11ShaderResourceView *screenTextureSRV = nullptr;
    int texWidth = 0, texHeight = 0;
    // Binary
    ID3D11ShaderResourceView *maskTextureSRV = nullptr;
    int maskWidth = 0, maskHeight = 0;
    // Reconstructor
    ID3D11ShaderResourceView *cleanTextureSRV = nullptr;
    int cleanWidth = 0, cleanHeight = 0;

    ImVec2 capturePos(100, 100);
    ImVec2 captureSize(400, 200);

    // English test
    std::unique_ptr<ITextDetector> textDetector = std::make_unique<TesseractDetector>("D:/another/LensTranslate/build/Debug/tessdata", "eng+rus+ukr");

    // Config Check
    if (!ConfigManager::Load("config/secrets.ini"))
    {

        MessageBoxA(nullptr, "Failed to load config/secrets.ini", "LensTranslate Config Error", MB_OK | MB_ICONERROR);

        return -1;
    }

    std::string deepLApiKey = ConfigManager::Get("DEEPL_API_KEY");

    if (deepLApiKey.empty())
    {

        MessageBoxA(nullptr, "DEEPL_API_KEY not found in config/secrets.ini", "LensTranslate Config Error", MB_OK | MB_ICONERROR);
    }

    std::unique_ptr<ITranslator> translator = std::make_unique<DeepLTranslator>(deepLApiKey);

    std::mutex ocrMutex;
    std::condition_variable ocrCV;

    // Translation
    std::mutex translationMutex;
    std::condition_variable translationCV;

    std::vector<TextLine> pendingTranslationLines;
    std::vector<TextLine> latestTranslatedLines;

    std::unordered_map<std::string, std::string> translationCache;

    bool hasTranslationJob = false;
    std::atomic<bool> translationRunning = true;

    std::uint64_t translationJobGeneration = 0;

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

    // worker
    std::thread ocrThread([&]()
                          {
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
        } });

    // translation worker
    std::thread translationThread([&]()
                                  {

        while (translationRunning) {

            std::vector<TextLine> lines;
            std::uint64_t jobGeneration = 0;

            {
                std::unique_lock<std::mutex> lock(translationMutex);
                translationCV.wait(lock, [&]() {
                    return hasTranslationJob || !translationRunning;
                });

                if (!translationRunning) {
                    break;
                }

                lines = pendingTranslationLines;
                jobGeneration = translationJobGeneration;

                hasTranslationJob = false;
            }

            for (auto& line : lines) {

                if (line.originalText.empty()) {
                    continue;
                }

                auto cacheIt = translationCache.find(line.originalText);

                if (cacheIt != translationCache.end()) {

                    line.translatedText = cacheIt->second;

                    continue;
                }

                std::string translated = translator->Translate(line.originalText, "UK");

                if (!translated.empty()) {

                    line.translatedText = translated;
                    translationCache[line.originalText] = translated;
                }
            }

            // OCR Check
            bool resultStillValid = false;

            {
                std::lock_guard<std::mutex> lock(ocrMutex);
                resultStillValid = jobGeneration == ocrGeneration;
            }

            if (!resultStillValid) {
                continue;
            }

            {
                std::lock_guard<std::mutex> lock(translationMutex);
                latestTranslatedLines = std::move(lines);
            }
        } });

    std::string lastTranslationSignature;

    auto resetPipelineState = [&]()
    {
        {
            std::lock_guard<std::mutex> lock(ocrMutex);

            latestTextRegions.clear();
            latestOcrFrame.release();

            hasNewOcrFrame = false;

            ++ocrGeneration;
        }

        {
            std::lock_guard<std::mutex> lock(translationMutex);

            pendingTranslationLines.clear();
            latestTranslatedLines.clear();

            hasTranslationJob = false;
        }

        previousValidationFrame.release();
        previousMotionFrame.release();
        latestCleanBackground.release();

        stableFrameCount = 0;

        lastTranslationSignature.clear();
    };

    auto GetDebugPreviewSize = [](int width, int height, float maxWidth, float maxHeight)
    {
        if (width <= 0 || height <= 0)
        {
            return ImVec2(0.0f, 0.0f);
        }

        float scaleX = maxWidth / static_cast<float>(width);
        float scaleY = maxHeight / static_cast<float>(height);

        float scale = std::min(1.0f, std::min(scaleX, scaleY));

        return ImVec2(width * scale, height * scale);
    };

    availableWindows = WindowCapturer::EnumeratedWindows(window.GetHWND());

    bool debugKeyPressed = false;

    // Main
    while (window.Update())
    {

        window.SetDebugMode(debugMode);
        window.BeginFrame();

        if (GetAsyncKeyState(VK_F3) & 0x8000)
        {

            if (!debugKeyPressed)
            {

                debugMode = !debugMode;
                debugKeyPressed = true;
            }
        }
        else
        {

            debugKeyPressed = false;
        }

        // Capture control
        ImGui::Begin("Capture Control", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

        bool desktopMode = captureMode == CaptureMode::DesktopLens;
        bool applicationMode = captureMode == CaptureMode::ApplicationWindow;

        if (ImGui::RadioButton("Desktop Lens", desktopMode))
        {

            if (!dxgiInitialized)
            {

                if (desktopCapturer.Initialize(window.GetDevice()))
                {

                    dxgiInitialized = true;
                }
                else
                {

                    MessageBoxA(nullptr, "Failed to initialize DXGI Desktop Duplication.", "LensTranslate", MB_OK | MB_ICONERROR);
                }
            }

            if (dxgiInitialized)
            {

                captureMode = CaptureMode::DesktopLens;
                // Excluded from capture
                window.SetCaptureExclusion(true);

                resetPipelineState();
            }
        }

        ImGui::SameLine();

        if (ImGui::RadioButton("Application Window", applicationMode))
        {

            captureMode = CaptureMode::ApplicationWindow;
            // Not need to exclude
            window.SetCaptureExclusion(false);

            resetPipelineState();
        }

        ImGui::Separator();

        if (captureMode == CaptureMode::ApplicationWindow)
        {

            if (ImGui::Button("Refresh applications"))
            {

                availableWindows = WindowCapturer::EnumeratedWindows(window.GetHWND());

                selectedWindowIndex = -1;

                applicationCapturer.ClearTarget();

                resetPipelineState();
            }

            ImGui::Separator();

            const char *previewText = "Select application...";

            if (selectedWindowIndex >= 0 && selectedWindowIndex < static_cast<int>(availableWindows.size()))
            {

                previewText = availableWindows[selectedWindowIndex].title.c_str();
            }

            // Debug checkbox
            ImGui::Separator();

            ImGui::Checkbox("Debug Mode", &debugMode);

            ImGui::SameLine();

            ImGui::TextDisabled("[F3]");

            if (ImGui::BeginCombo("Application", previewText))
            {

                for (int i = 0; i < static_cast<int>(availableWindows.size()); ++i)
                {

                    bool selected = i == selectedWindowIndex;

                    if (ImGui::Selectable(availableWindows[i].title.c_str(), selected))
                    {

                        selectedWindowIndex = i;

                        applicationCapturer.SetTargetWindow(availableWindows[i].hwnd);

                        resetPipelineState();
                    }

                    if (selected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }

                ImGui::EndCombo();
            }

            if (applicationCapturer.IsTargetValid())
            {

                ImGui::Text("Status: capturing application");
            }
            else
            {

                ImGui::TextDisabled("Status: select an application");
            }
        }

        ImGui::End();

        bool lensMoving = false;

        // DESKTOP LENS
        if (captureMode == CaptureMode::DesktopLens)
        {

            // UI
            ImGui::SetNextWindowPos(capturePos, ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(captureSize, ImGuiCond_FirstUseEver);

            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.2f));

            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.0f, 0.0f, 1.0f));

            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);

            ImGui::Begin("Lens", nullptr, ImGuiWindowFlags_NoSavedSettings);

            ImGui::Dummy(ImVec2(200.0f, 100.0f));

            // Remove Frame On Move
            capturePos = ImGui::GetWindowPos();
            captureSize = ImGui::GetWindowSize();

            static ImVec2 previousCapturePos = capturePos;
            static ImVec2 previousCaptureSize = captureSize;

            bool lensChanged =
                std::abs(capturePos.x - previousCapturePos.x) > 0.1f ||
                std::abs(capturePos.y - previousCapturePos.y) > 0.1f ||
                std::abs(captureSize.x - previousCaptureSize.x) > 0.1f ||
                std::abs(captureSize.y - previousCaptureSize.y) > 0.1f;

            lensMoving = lensChanged;

            if (lensChanged)
            {

                {
                    std::lock_guard<std::mutex> lock(ocrMutex);

                    latestTextRegions.clear();

                    ++ocrGeneration;
                }

                lastTranslationSignature.clear();
            }

            previousCapturePos = capturePos;
            previousCaptureSize = captureSize;

            ImGui::End();

            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
        }

        // Capture source
        cv::Mat croppedFrame;

        bool frameCaptured = false;

        if (captureMode == CaptureMode::DesktopLens)
        {

            if (dxgiInitialized && desktopCapturer.AcquireNextFrame(currentFrame))
            {
                int rectX = std::max(0, static_cast<int>(capturePos.x));
                int rectY = std::max(0, static_cast<int>(capturePos.y));
                int rectW = std::min(static_cast<int>(captureSize.x), currentFrame.cols - rectX);
                int rectH = std::min(static_cast<int>(captureSize.y), currentFrame.rows - rectY);

                if (rectW > 0 && rectH > 0 && !currentFrame.empty())
                {
                    cv::Rect roi(rectX, rectY, rectW, rectH);

                    croppedFrame = currentFrame(roi).clone();

                    frameCaptured = true;
                }
            }
        }
        else
        {
            RECT targetRect{};

            // Position follow the target window
            if (applicationCapturer.GetClientScreenRect(targetRect))
            {
                capturePos = ImVec2(
                    static_cast<float>(targetRect.left),
                    static_cast<float>(targetRect.top)
                );
                captureSize = ImVec2(
                    static_cast<float>(targetRect.right - targetRect.left),
                    static_cast<float>(targetRect.bottom - targetRect.top)
                );
            }

            // Capture is independent from position tracking
            if (applicationCapturer.Capture(croppedFrame))
            {
                frameCaptured = !croppedFrame.empty();
            }
        }


        if (frameCaptured && !croppedFrame.empty())
        {

            cv::Mat grayFrame;

            if (croppedFrame.channels() == 4)
            {
                cv::cvtColor(croppedFrame, grayFrame, cv::COLOR_BGRA2GRAY);
            }
            else
            {
                cv::cvtColor(croppedFrame, grayFrame, cv::COLOR_BGR2GRAY);
            }
            cv::Mat smallFrame;

            cv::resize(grayFrame, smallFrame, cv::Size(), 0.25, 0.25, cv::INTER_AREA);

            bool sceneMoving = false;

            if (!previousMotionFrame.empty() && previousMotionFrame.size() == smallFrame.size())
            {
                cv::Mat diff;

                cv::absdiff(previousMotionFrame, smallFrame, diff);

                cv::threshold(diff, diff, PIXEL_DIFF_THRESHOLD, 255, cv::THRESH_BINARY);

                double changedRatio =
                    static_cast<double>(cv::countNonZero(diff)) / static_cast<double>(diff.total());

                if (changedRatio > MOTION_RATIO_THRESHOLD)
                {
                    sceneMoving = true;
                }
            }

            smallFrame.copyTo(previousMotionFrame);

            if (sceneMoving)
            {
                stableFrameCount = 0;

                {
                    std::lock_guard<std::mutex> lock(ocrMutex);

                    latestTextRegions.clear();

                    hasNewOcrFrame = false;

                    ++ocrGeneration;
                }

                lastTranslationSignature = "";
            }
            else
            {
                ++stableFrameCount;
            }

            bool sceneStable = stableFrameCount >= REQUIRED_STABLE_FRAMES;

            if (!lensMoving && sceneStable)
            {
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

            std::vector<TextLine> textLines = TextLineBuilder::BuildLines(textRegions);

            // Fast way filter
            std::vector<TextLine> translatableLines;

            translatableLines.reserve(textLines.size());

            for (const auto &line : textLines)
            {
                if (ShouldTranslateLine(line))
                {
                    translatableLines.push_back(line);
                }
            }

            std::string translationSignature;

            for (const auto &line : translatableLines)
            {

                translationSignature += line.originalText;
                translationSignature += "|";
            }

            if (!translatableLines.empty() && translationSignature != lastTranslationSignature)
            {

                std::uint64_t currentGeneration;

                {
                    std::lock_guard<std::mutex> lock(ocrMutex);
                    currentGeneration = ocrGeneration;
                }

                {
                    std::lock_guard<std::mutex> lock(translationMutex);
                    pendingTranslationLines = translatableLines;

                    translationJobGeneration = currentGeneration;

                    hasTranslationJob = true;
                }

                lastTranslationSignature = translationSignature;

                translationCV.notify_one();
            }
            else if (translatableLines.empty())
            {

                lastTranslationSignature = "";

                std::lock_guard<std::mutex> lock(translationMutex);
                latestTranslatedLines.clear();
            }

            bool textRegionChanged = false;

            if (!sceneMoving &&
                !previousValidationFrame.empty() &&
                previousValidationFrame.size() == croppedFrame.size())
            {

                for (const auto &region : textRegions)
                {

                    const cv::Rect &box = region.box;
                    cv::Rect safeBox = box & cv::Rect(0, 0, croppedFrame.cols, croppedFrame.rows);

                    if (safeBox.width <= 0 || safeBox.height <= 0)
                    {

                        continue;
                    }

                    cv::Mat oldRegion = previousValidationFrame(safeBox);

                    cv::Mat newRegion = croppedFrame(safeBox);

                    cv::Mat diff;

                    cv::absdiff(oldRegion, newRegion, diff);

                    cv::Scalar meanDiff = cv::mean(diff);

                    double difference = (meanDiff[0] + meanDiff[1] + meanDiff[2]) / 3.0f;

                    if (difference > 15.0)
                    {
                        textRegionChanged = true;
                        break;
                    }
                }
            }

            if (textRegionChanged)
            {
                {
                    std::lock_guard<std::mutex> lock(ocrMutex);

                    latestTextRegions.clear();

                    ++ocrGeneration;
                }

                textRegions.clear();

                lastTranslationSignature = "";
            }

            std::vector<cv::Rect> textBoxes;

            textBoxes.reserve(translatableLines.size());

            for (const auto &region : translatableLines)
            {
                textBoxes.push_back(region.box);
            }

            cv::Mat textMask = TextMaskGenerator::GenerateMask(croppedFrame, textBoxes);

            cv::Mat cleanBackground;

            if (!textMask.empty() && cv::countNonZero(textMask) > 0)
            {

                BackgroundReconstructor::ProcessFrame(croppedFrame, textMask, cleanBackground, InpaintMethod::Telea);

                cleanBackground.copyTo(latestCleanBackground);
            }
            else
            {
                if (croppedFrame.channels() == 4)
                {
                    cv::cvtColor(croppedFrame, cleanBackground, cv::COLOR_BGRA2BGR);
                }
                else
                {
                    cleanBackground = croppedFrame.clone();
                }
            }

            cv::Mat maskPreview;

            if (!textMask.empty())
            {
                cv::cvtColor(textMask, maskPreview, cv::COLOR_GRAY2BGRA);

                TextureUtils::LoadTextureFromMat(window.GetDevice(), maskPreview, &maskTextureSRV, maskWidth, maskHeight);
            }

            if (!cleanBackground.empty())
            {

                TextureUtils::LoadTextureFromMat(window.GetDevice(), cleanBackground, &cleanTextureSRV, cleanWidth, cleanHeight);
            }

            croppedFrame.copyTo(previousValidationFrame);

            for (const auto &box : textBoxes)
            {
                cv::Rect safeBox = box & cv::Rect(0, 0, croppedFrame.cols, croppedFrame.rows);

                if (safeBox.width > 0 && safeBox.height > 0)
                {
                    cv::rectangle(croppedFrame, box, cv::Scalar(0, 255, 0, 255), 2);
                }
            }

            TextureUtils::LoadTextureFromMat(window.GetDevice(), croppedFrame, &screenTextureSRV, texWidth, texHeight);
        }

        // Overlay lines
        std::vector<TextLine> overlayLines;
        {
            std::lock_guard<std::mutex> lock(translationMutex);
            overlayLines = latestTranslatedLines;
        }

        bool renderOverlay = false;

        if (captureMode == CaptureMode::DesktopLens)
        {
            renderOverlay = true;
        }
        else
        {
            HWND targetWindow    = applicationCapturer.GetTargetWindow();
            HWND foregroundWindow = GetForegroundWindow();

            bool targetIsForeground = false;

            if (targetWindow != nullptr && foregroundWindow != nullptr)
            {
                HWND targetRoot     = GetAncestor(targetWindow,    GA_ROOT);
                HWND foregroundRoot = GetAncestor(foregroundWindow, GA_ROOT);

                targetIsForeground = targetRoot == foregroundRoot;
            }

            // Allow the overlay to stay visible
            bool lensTranslateIsForeground = foregroundWindow == window.GetHWND();

            renderOverlay =
                applicationCapturer.IsTargetValid() &&
                (targetIsForeground || lensTranslateIsForeground);
        }

        if (renderOverlay)
        {

            AdaptiveTextRenderer::Render(cleanTextureSRV, cleanWidth, cleanHeight, latestCleanBackground, capturePos, overlayLines);
        }

        if (debugMode)
        {
            if (captureMode == CaptureMode::ApplicationWindow)
            {
                ImGui::SetNextWindowSize(ImVec2(500.0f, 650.0f), ImGuiCond_Always);
            }
            else
            {

                ImGui::SetNextWindowSize(ImVec2(700.0f, 700.0f), ImGuiCond_Always);
            }

            ImGui::Begin("Translator Panel", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::Text("OCR");

            std::vector<TextRegion> displayRegions;
            {
                std::lock_guard<std::mutex> lock(ocrMutex);

                displayRegions = latestTextRegions;
            }

            ImGui::Separator();

            ImGui::Text("Detected text: %d", static_cast<int>(displayRegions.size()));

            ImGui::BeginChild("DetectedTextScroll", ImVec2(0.0f, 120.0f), true, ImGuiWindowFlags_AlwaysHorizontalScrollbar);

            if (displayRegions.empty())
            {

                ImGui::TextDisabled("No text detected");
            }
            else
            {

                for (const auto &region : displayRegions)
                {

                    ImGui::Text("%s [%.1f%%]", region.text.c_str(), region.confidence);
                }
            }

            ImGui::EndChild();

            // Test screen
            if (screenTextureSRV)
            {
                ImGui::Text("Source Frame: %d x %d px", texWidth, texHeight);

                ImVec2 sourcePreviewSize = GetDebugPreviewSize(texWidth, texHeight, 420.0f, 240.0f);
                ImGui::Image((void *)screenTextureSRV, sourcePreviewSize);
            }
            else
            {
                ImGui::Text("Waiting for display texture...");
            }

            // Mask
            if (maskTextureSRV)
            {
                ImGui::Separator();

                ImGui::Text("Binary Text Mask");

                ImVec2 maskPreviewSize = GetDebugPreviewSize(maskWidth, maskHeight, 420.0f, 240.0f);
                ImGui::Image((void *)screenTextureSRV, maskPreviewSize);

                // Background
                if (cleanTextureSRV)
                {
                    ImGui::Separator();

                    ImGui::Text("Reconstructed Background - Telea");

                    ImVec2 backgroundPreviewSize = GetDebugPreviewSize(cleanWidth, cleanHeight, 420.0f, 240.0f);
                    ImGui::Image((void *)cleanTextureSRV, backgroundPreviewSize);
                }

                // Translation
                std::vector<TextLine> displayTranslation;

                {
                    std::lock_guard<std::mutex> lock(translationMutex);
                    displayTranslation = latestTranslatedLines;
                }

                ImGui::Separator();

                ImGui::Text("Translation: %d", static_cast<int>(displayTranslation.size()));

                ImGui::BeginChild("TranslationScroll", ImVec2(0.0f, 120.0f), true);

                if (displayTranslation.empty())
                {

                    ImGui::TextDisabled("Waiting for translation...");
                }
                else
                {

                    for (const auto &line : displayTranslation)
                    {

                        ImGui::TextWrapped("%s -> %s", line.originalText.c_str(), line.translatedText.c_str());

                        ImGui::Separator();
                    }
                }

                ImGui::EndChild();

                // Final frame test
                if (cleanTextureSRV)
                {

                    ImGui::Separator();

                    ImGui::Text("Final Result");

                    ImVec2 finalSize(static_cast<float>(cleanWidth), static_cast<float>(cleanHeight));
                    ImGui::Image((void *)cleanTextureSRV, finalSize);

                    // Cords
                    ImVec2 imagePos = ImGui::GetItemRectMin();

                    // Translate over the back
                    AdaptiveTextRenderer::RenderPreviewText(latestCleanBackground, imagePos, finalSize, cleanWidth, cleanHeight, overlayLines);
                }
            }

            ImGui::End();
        }
        window.EndFrame();
    }

    ocrRunning = false;
    ocrCV.notify_all();

    translationRunning = false;
    translationCV.notify_all();

    if (ocrThread.joinable())
    {
        ocrThread.join();
    }

    if (screenTextureSRV)
    {
        screenTextureSRV->Release();
    }

    if (maskTextureSRV)
    {
        maskTextureSRV->Release();
    }

    if (translationThread.joinable())
    {
        translationThread.join();
    }

    return 0;
}
