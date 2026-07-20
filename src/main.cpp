#include <windows.h>
#include <iostream>

#include "UI/OverlayWindow.h"
#include "Capture/DXGICapturer.h"
#include "UI/TextureUtils.h"

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    OverlayWindow window;
    if (!window.Initialize(hInstance, 1280, 800)) {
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

        while (window.Update()) {

            window.BeginFrame();
            
            //Screen capture
            if (capturer.AcquireNextFrame(currentFrame)) {

                TextureUtils::LoadTextureFromMat(window.GetDevice(), currentFrame, &screenTextureSRV, texWidth, texHeight);

            }

        ImGuiIO io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(0,0));
        ImGui::SetNextWindowSize(io.DisplaySize);

        ImGui::Begin("Lens", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoResize);
        ImGui::Text("Pipeline Stage 1: DXGI Screen Capture Preview");

        if (screenTextureSRV) {
            float previewWidth = 1600.0f;
            float aspectRatio = static_cast<float>(texHeight) / static_cast<float>(texWidth);
            float previewHeight = previewWidth * aspectRatio;

            ImGui::Image ((void*)screenTextureSRV, ImVec2(previewWidth, previewHeight));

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