#pragma once

#include <d3d11.h>
#include <opencv2/opencv.hpp>
#include <vector>

#include "imgui.h"
#include "CV/TextLine.h"


class AdaptiveTextRenderer {
public:
    static void Render(ID3D11ShaderResourceView* cleanTexture, int textureWidth, int textureHeight,
    const cv::Mat& cleanBackground, const ImVec2& capturePos, const std::vector<TextLine>& lines);
    
    static void RenderPreviewText(const cv::Mat& cleanBackground, const ImVec2& imagePos, const ImVec2& imageSize,
    int imageWidth, int imageHeight, const std::vector<TextLine>& lines);

private:
    static float FindFontSize(ImFont* font, const std::string& text, float width, float height);
    static ImU32 ChooseTextColor(const cv::Mat& background, const cv::Rect& region);
};
