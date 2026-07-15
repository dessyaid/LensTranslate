#include <windows.h>
#include <iostream>

#include "UI/OverlayWindow.h"
#include "Capture/DXGICapturer.h"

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

        while (window.Update()) {

            window.BeginFrame();
            
            //Screen capture
            if (capturer.AcquireNextFrame(currentFrame)) {

            }

        ImGuiIO io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(0,0));
        ImGui::SetNextWindowSize(io.DisplaySize);

        ImGui::Begin("Lens", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoResize);
        ImGui::Text("Pipeline: ACTIVE");

        if (!currentFrame.empty()) {
            ImGui::Text("Screen captured: %d x %d px", currentFrame.cols, currentFrame.rows);
        } else {
            ImGui::Text("Screen captured: WAITING FOR FRAME...");
        }

        ImGui::End();

        window.EndFrame();
    }

    return 0;
}