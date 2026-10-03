#pragma once
#include <windows.h>
#include <d3d11.h>
#include <tchar.h>
#include "imgui.h"

class OverlayWindow {
public:
    OverlayWindow();
    ~OverlayWindow();

    //Window and DX11
    bool Initialize(HINSTANCE hInstance, int width, int height);

    bool Update();

    void BeginFrame();

    void EndFrame();

    void Shutdown();

    ID3D11Device* GetDevice() const {return m_pd3dDevice;}

    HWND GetHWND() const {return m_hWnd;}

    void SetCaptureExclusion(bool enabled);

    void SetDebugMode(bool enabled) {m_DebugMode = enabled;}

private:
    bool CreateDeviceD3D();
    void CleanupDeviceD3D();
    void CreateRenderTarget();
    void CleanupRenderTarget();

    static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    HWND m_hWnd = nullptr;
    WNDCLASSEX m_WindowClass{};
    
    ID3D11Device* m_pd3dDevice = nullptr;
    ID3D11DeviceContext* m_pd3dDeviceContext = nullptr;
    IDXGISwapChain* m_pSwapChain = nullptr;
    ID3D11RenderTargetView* m_mainRenderTargetView = nullptr;

    bool m_DebugMode = true;
};
