#pragma once
#include <d3d11.h>
#include <opencv2/opencv.hpp>

class TextureUtils {
public:
static bool LoadTextureFromMat(ID3D11Device* device, const cv::Mat& image, ID3D11ShaderResourceView** outSRV, int& outWidth, int& outHeight);
};