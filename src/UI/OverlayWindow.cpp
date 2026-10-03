#include <dwmapi.h>
#include <filesystem>
#pragma comment(lib, "dwmapi.lib")

#include "UI/OverlayWindow.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_dx11.h"
#include <imgui_impl_win32.h>


static OverlayWindow* g_CurrentWindowInstance = nullptr;

OverlayWindow::OverlayWindow() {
    g_CurrentWindowInstance = this;
}

OverlayWindow::~OverlayWindow() {
    Shutdown();
}


// Helper
static std::filesystem::path GetExecutableDirectory() {

    char path[MAX_PATH];

    GetModuleFileNameA(nullptr, path, MAX_PATH);

    return std::filesystem::path(path).parent_path();
}

bool OverlayWindow::Initialize(HINSTANCE hInstance, int width, int height) {
    m_WindowClass = { sizeof(WNDCLASSEX), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(NULL), NULL, NULL, (HBRUSH)GetStockObject(BLACK_BRUSH), NULL, _T("OverlayWindowClass"), NULL};
    RegisterClassEx(&m_WindowClass);

    m_hWnd = CreateWindowEx(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT, m_WindowClass.lpszClassName, _T("Lens Translate Overlay"), 
    WS_POPUP, 0, 0, width, height, NULL, NULL, m_WindowClass.hInstance, NULL);

    MARGINS margins = {-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(m_hWnd, &margins);

    SetLayeredWindowAttributes(m_hWnd, RGB(0,0,0), 0, LWA_COLORKEY);

    if (!CreateDeviceD3D()) {
        Shutdown();
        return false;
    }

    ShowWindow(m_hWnd, SW_SHOWDEFAULT);
    UpdateWindow(m_hWnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    // Font Cyrillic
    ImGuiIO& io = ImGui::GetIO();

    std::filesystem::path fontPath = GetExecutableDirectory() / "assets" / "fonts" / "segoeui.ttf";
    
    ImFont* font = io.Fonts->AddFontFromFileTTF(
        fontPath.string().c_str(), 18.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic()
    );

    if (!font) {
        MessageBoxA (nullptr, fontPath.string().c_str(),"Failed to load font", MB_OK | MB_ICONERROR);

        return false;
    }

    ImGui::StyleColorsDark();

    ImGui_ImplWin32_Init(m_hWnd);
    ImGui_ImplDX11_Init(m_pd3dDevice, m_pd3dDeviceContext);

    return true;
}


void OverlayWindow::SetCaptureExclusion(bool enabled) {

    if (!m_hWnd) {
        return;
    }

    DWORD affinity = enabled ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;

    SetWindowDisplayAffinity(m_hWnd, affinity);
}

bool OverlayWindow::Update() {
    MSG msg;
    while (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (msg.message == WM_QUIT) {
            return false;
        }
    }
    return true;
}

void OverlayWindow::BeginFrame() {
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    static bool isEditMode = true;
    static bool KeyPressed = false;

    //Button Choose
    if (GetAsyncKeyState(VK_F2) & 0x8000) {
        if(!KeyPressed) {
            isEditMode = !isEditMode;
            KeyPressed = true;
        }
    } else {
        KeyPressed = false;
    }

    LONG_PTR exStyle = GetWindowLongPtr(m_hWnd, GWL_EXSTYLE);
    if (isEditMode) {
        if (exStyle & WS_EX_TRANSPARENT) {
            SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, exStyle & ~WS_EX_TRANSPARENT);
        }
    } else {
        if (!(exStyle & WS_EX_TRANSPARENT)) {
            SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, exStyle | WS_EX_TRANSPARENT);
        }
    }


    if (m_DebugMode){

        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::Begin("Overlay Status", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
        if (isEditMode) {
            ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "[Key] EDIT MODE: Active");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "[Key] WORK MODE: Active");
        }
        ImGui::End();
    }
}

void OverlayWindow::EndFrame() {
    ImGui::Render();

    const float clear_color_with_alpha[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    m_pd3dDeviceContext->OMSetRenderTargets(1, &m_mainRenderTargetView, NULL);
    m_pd3dDeviceContext->ClearRenderTargetView(m_mainRenderTargetView, clear_color_with_alpha);

    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    m_pSwapChain->Present(1,0); //V-sync
}

void OverlayWindow::Shutdown() {
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();

    if (m_hWnd) {
        DestroyWindow(m_hWnd);
        m_hWnd = nullptr;
    }

    if (m_WindowClass.lpszClassName) {
        UnregisterClass(m_WindowClass.lpszClassName, m_WindowClass.hInstance);
        m_WindowClass.lpszClassName = nullptr;
    }
}

bool OverlayWindow::CreateDeviceD3D() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
#ifdef _DEBUG
    createDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION,
        &sd, &m_pSwapChain, &m_pd3dDevice, &featureLevel, &m_pd3dDeviceContext
    );

    if (res != S_OK) return false;

    CreateRenderTarget();
    return true;
}

void OverlayWindow::CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (m_pSwapChain) { m_pSwapChain->Release(); m_pSwapChain = nullptr; }
    if (m_pd3dDeviceContext) { m_pd3dDeviceContext->Release(); m_pd3dDeviceContext = nullptr; }
    if (m_pd3dDevice) { m_pd3dDevice->Release(); m_pd3dDevice = nullptr; }
}

void OverlayWindow::CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        m_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &m_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

void OverlayWindow::CleanupRenderTarget() {
    if (m_mainRenderTargetView) { m_mainRenderTargetView->Release(); m_mainRenderTargetView = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT WINAPI OverlayWindow::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (g_CurrentWindowInstance && g_CurrentWindowInstance->m_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED) {
            g_CurrentWindowInstance->CleanupRenderTarget();
            g_CurrentWindowInstance->m_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            g_CurrentWindowInstance->CreateRenderTarget();
        }
        return 0;

    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU)
            return 0;
        break;

    case WM_NCHITTEST:
        return HTCLIENT;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}