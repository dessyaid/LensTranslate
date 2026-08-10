#include <windows.h>
#include <iostream>

#include "UI/OverlayWindow.h"
#include "Capture/DXGICapturer.h"
#include "UI/TextureUtils.h"
#include "CV/BackgroundReconstructor.h"

__attribute__((force_align_arg_pointer))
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
    ID3D11ShaderResourceView* screenTextureSRV = nullptr;
    int texWidth = 0, texHeight = 0;
    ImVec2 capturePos(100, 100);
    ImVec2 captureSize(400, 200);

        while (window.Update()) {

            window.BeginFrame();
            
            //Screen capture
            if (capturer.AcquireNextFrame(currentFrame)) {

                ImGui::SetNextWindowPos(capturePos, ImGuiCond_FirstUseEver);
                ImGui::SetNextWindowPos(captureSize, ImGuiCond_FirstUseEver);

                ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.2f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.0f, 0.0f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);

                ImGui::Begin("Lens", nullptr, ImGuiWindowFlags_NoSavedSettings);

                ImGui::Dummy(ImVec2(200.0f, 100.0f));

                capturePos = ImGui::GetWindowPos();
                captureSize = ImGui::GetWindowSize();

                ImGui::End();

                ImGui::PopStyleVar();
                ImGui::PopStyleColor(2);

                int rectX = std::max(0, static_cast<int>(capturePos.x));
                int rectY = std::max(0, static_cast<int>(capturePos.y));
                int rectW = std::min(static_cast<int>(captureSize.x), currentFrame.cols - rectX);
                int rectH = std::min(static_cast<int>(captureSize.y), currentFrame.rows - rectY);

                if (rectW > 0 && rectH > 0 && !currentFrame.empty()) {
                    cv::Rect roi(rectX, rectY, rectW, rectH);
                    
                    cv::Mat croppedFrame = currentFrame(roi);

                    cv::Mat textMask, cleanBackground;
                    
                    //Reconstructor test
                    //BackgroundReconstructor::ProcessFrame(croppedFrame, textMask, cleanBackground);
                    //TextureUtils::LoadTextureFromMat(window.GetDevice(), cleanBackground, &screenTextureSRV, texWidth, texHeight);
                    TextureUtils::LoadTextureFromMat(window.GetDevice(), croppedFrame, &screenTextureSRV, texWidth, texHeight);
                }
            }
        
        ImGui::Begin("Translator Panel", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("Pipeline Stage 2: Fragment Capture");

        if (screenTextureSRV) {
            ImGui::Text("Source Frame: %d x %d px", texWidth, texHeight);

            ImGui::Image ((void*)screenTextureSRV, ImVec2(static_cast<float>(texWidth), static_cast<float>(texHeight)));

        } else {
            ImGui::Text("Waiting for display texture...");
        }

        ImGui::End();

        window.EndFrame();
    }

    if(screenTextureSRV) {
        screenTextureSRV->Release();
    }

    return 0;
}