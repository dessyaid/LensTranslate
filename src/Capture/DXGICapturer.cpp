#include "Capture/DXGICapturer.h"
#include <iostream>
#include <opencv2/opencv.hpp>


DXGICapturer::DXGICapturer() {}

DXGICapturer:: ~DXGICapturer() {
    ReleaseFrame();
    if (m_DeskDupl) m_DeskDupl->Release();
}

bool DXGICapturer::Initialize(ID3D11Device* device) {
    m_Device = device;
    m_Device->GetImmediateContext(&m_DeviceContext);

    IDXGIDevice* dxgiDevice = nullptr;
    if (FAILED(m_Device->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice))) {
        std::cerr << "[Capture] Failed to get DXGI Device" << std::endl;
        return false;
    }

    IDXGIAdapter* dxgiAdapter = nullptr;
    dxgiDevice->GetParent(__uuidof(IDXGIAdapter), (void**)&dxgiAdapter);
    dxgiDevice->Release();

    //First monitor
    IDXGIOutput* dxgiOutput = nullptr;
    if (FAILED(dxgiAdapter->EnumOutputs(0, &dxgiOutput))) {
        std::cerr << "[Capture] No output found" << std::endl;
        dxgiAdapter->Release();
        return false;
    }
    dxgiAdapter->Release();

    IDXGIOutput1* dxgiOutput1 = nullptr;
    dxgiOutput->QueryInterface(__uuidof(IDXGIOutput1), (void**)&dxgiOutput1);
    dxgiOutput->Release();

    //Desk duplication
    HRESULT hr = dxgiOutput1->DuplicateOutput(m_Device, &m_DeskDupl);
    dxgiOutput1->Release();

    if (FAILED(hr)){
        std::cerr <<"[Capture] Failed to duplicate output. Error: " << hr << std::endl;
        return false;
    }
    std::cout << "[Capture] DXGI Desktop Duplication initialized successfully" << std::endl;
    return true;
}

bool DXGICapturer::AcquireNextFrame(cv::Mat& outFrame) {
    if (!m_DeskDupl) {
        return false;
    }

    ReleaseFrame(); //Next shot

    DXGI_OUTDUPL_FRAME_INFO frameInfo;
    HRESULT hr = m_DeskDupl->AcquireNextFrame(100, &frameInfo, &m_DesktopResource);
    
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        return false; //Nothing new
    }

    if (FAILED(hr)) {
        std::cerr << "[Capture] Failed to acquire next frame" <<std::endl;
        return false;
    }

    m_IsFrameAcquired = true;

    //DirectX -> cv::Mat
    ID3D11Texture2D* acquireTex = nullptr;
    if (FAILED(m_DesktopResource->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&acquireTex))) {
        return false;
    }

    D3D11_TEXTURE2D_DESC desc;
    acquireTex->GetDesc(&desc);

    D3D11_TEXTURE2D_DESC stageDesc = desc;
    stageDesc.Usage = D3D11_USAGE_STAGING;
    stageDesc.BindFlags = 0;
    stageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    stageDesc.MiscFlags = 0;

    ID3D11Texture2D* stageTex = nullptr;
    if(SUCCEEDED(m_Device->CreateTexture2D(&stageDesc, nullptr, &stageTex))) {
        m_DeviceContext->CopyResource(stageTex, acquireTex);

        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(m_DeviceContext->Map(stageTex, 0, D3D11_MAP_READ, 0, &mapped))) {
            //Buffer Win to cv::Mat
            cv::Mat temp(desc.Height, desc.Width, CV_8UC4, mapped.pData, mapped.RowPitch);
            temp.copyTo(outFrame); //Copy matrix
            
            m_DeviceContext->Unmap(stageTex, 0);
        }
        
        stageTex->Release();
    }

    acquireTex->Release();
    return true;
}

void DXGICapturer::ReleaseFrame() {
    if (m_IsFrameAcquired && m_DeskDupl) {
        m_DeskDupl->ReleaseFrame();
        m_DesktopResource->Release();
        m_DesktopResource = nullptr;
        m_IsFrameAcquired = false;
    }
}

