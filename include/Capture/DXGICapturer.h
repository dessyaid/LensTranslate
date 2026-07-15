#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <opencv2/opencv.hpp>
#include <memory>

class DXGICapturer {
public:
    DXGICapturer();
    ~DXGICapturer();

    bool Initialize(ID3D11Device* device);

    bool AcquireNextFrame(cv::Mat& frame);

    void ReleaseFrame();

private:
    ID3D11Device* m_Device = nullptr;
    ID3D11DeviceContext* m_DeviceContext = nullptr;
    IDXGIOutputDuplication* m_DeskDupl = nullptr;
    IDXGIResource* m_DesktopResource = nullptr;

    bool m_IsFrameAcquired = false;
};
