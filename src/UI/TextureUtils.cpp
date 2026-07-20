#include "UI/TextureUtils.h"
#include <iostream>

bool TextureUtils::LoadTextureFromMat(ID3D11Device* device, const cv::Mat& image, ID3D11ShaderResourceView** outSRV, int& outWidth, int& outHeight) {
    if (image.empty() || !device) return false;

    outWidth = image.cols;
    outHeight = image.rows;

    cv::Mat formattedImage;
    if (image.channels() == 3) {
        cv::cvtColor(image, formattedImage, cv::COLOR_BGR2BGRA);
    } else {
        formattedImage = image;
    }

    if (*outSRV) {
        (*outSRV)->Release();
        *outSRV = nullptr;
    }

    D3D11_TEXTURE2D_DESC desc;
    ZeroMemory(&desc, sizeof(desc));
    desc.Width = outWidth;
    desc.Height = outHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; 
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = 0;

    D3D11_SUBRESOURCE_DATA subResource;
    ZeroMemory(&subResource, sizeof(subResource));
    subResource.pSysMem = formattedImage.data;
    subResource.SysMemPitch = static_cast<UINT>(formattedImage.step);

    ID3D11Texture2D* pTexture = nullptr;
    HRESULT hr = device->CreateTexture2D(&desc, &subResource, &pTexture);
    if (FAILED(hr)) {
        std::cerr << "[TextureUtils] Failed to create D3D11 Texture2D" << std::endl;
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
    ZeroMemory(&srvDesc, sizeof(srvDesc));
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = desc.MipLevels;

    hr = device->CreateShaderResourceView(pTexture, &srvDesc, outSRV);
    pTexture->Release();

    if (FAILED(hr)) {
        std::cerr << "[TextureUtils] Failed to create Shader Resource View" << std::endl;
        return false;
    }

    return true;
}