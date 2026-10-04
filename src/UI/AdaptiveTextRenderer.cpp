#include "UI/AdaptiveTextRenderer.h"

#include <algorithm>
#include <cfloat>

float AdaptiveTextRenderer::FindFontSize(ImFont *font, const std::string &text, float width, float height)
{

    constexpr float padding = 4.0f;

    float availableWidth = std::max(1.0f, width - padding * 2.0f);

    float availableHeight = std::max(1.0f, height - padding * 2.0f);

    float minSize = 8.0f;

    float maxSize = std::max(minSize, height * 1.5f);

    float bestSize = minSize;

    // Font size search
    for (int i = 0; i < 12; ++i)
    {

        float candidate = (minSize + maxSize) / 2.0f;

        ImVec2 textSize = font->CalcTextSizeA(candidate, FLT_MAX, availableWidth, text.c_str());

        bool fits = textSize.x <= availableWidth && textSize.y <= availableHeight;

        if (fits)
        {

            bestSize = candidate;
            minSize = candidate;
        }
        else
        {
            maxSize = candidate;
        }
    }

    return bestSize;
}

ImU32 AdaptiveTextRenderer::ChooseTextColor(const cv::Mat &backgroud, const cv::Rect &region)
{
    if (backgroud.empty())
    {
        return IM_COL32(255, 255, 255, 255);
    }

    cv::Rect bounds(0, 0, backgroud.cols, backgroud.rows);

    cv::Rect safeRegion = region & bounds;

    if (safeRegion.width <= 0 || safeRegion.height <= 0)
    {
        return IM_COL32(255, 255, 255, 255);
    }

    cv::Scalar mean = cv::mean(backgroud(safeRegion));

    double luminance = 0.0;

    if (backgroud.channels() >= 3)
    {

        // OpenCV BGR
        luminance = 0.114 * mean[0] + 0.587 * mean[1] + 0.299 * mean[2];
    }
    else
    {
        luminance = mean[0];
    }

    // Light back -> black text
    if (luminance > 140.0)
    {
        return IM_COL32(20, 20, 20, 255);
    }

    // Dark back -> white text
    return IM_COL32(245, 245, 245, 255);
}

void AdaptiveTextRenderer::Render(ID3D11ShaderResourceView *cleanTexture, int textureWidth, int textureHeight,
                                  const cv::Mat &cleanBackground, const ImVec2 &capturePos, const std::vector<TextLine> &lines)
{

    if (!cleanTexture || textureWidth <= 0 || textureHeight <= 0 || lines.empty())
    {
        return;
    }

    ImDrawList *drawList = ImGui::GetForegroundDrawList();

    ImFont *font = ImGui::GetFont();

    constexpr float padding = 4.0f;

    for (const auto &line : lines)
    {

        if (line.translatedText.empty())
        {
            continue;
        }

        cv::Rect bounds(0, 0, textureWidth, textureHeight);
        cv::Rect box = line.box & bounds;

        if (box.width <= 0 || box.height <= 0)
        {
            continue;
        }

        // Restored back
        ImVec2 screenMin(capturePos.x + box.x, capturePos.y + box.y);
        ImVec2 screenMax(screenMin.x + box.width, screenMin.y + box.height);

        ImVec2 uvMin(static_cast<float>(box.x) / textureWidth, static_cast<float>(box.y) / textureHeight);
        ImVec2 uvMax(static_cast<float>(box.x + box.width) / textureWidth, static_cast<float>(box.y + box.height) / textureHeight);

        drawList->AddImage(reinterpret_cast<ImTextureID>(cleanTexture), screenMin, screenMax, uvMin, uvMax);

        // Height = 3 * box height to scales with detected
        float fontSize = FindFontSize(font, line.translatedText,
                                      static_cast<float>(box.width),
                                      static_cast<float>(box.height) * 1.5f);

        float availableWidth = std::max(1.0f, static_cast<float>(box.width) - padding * 2.0f);

        ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, availableWidth, line.translatedText.c_str());

        float desiredRenderHeight = std::max(static_cast<float>(box.height), textSize.y + padding * 2.0f);

        // Prevent outside rendering
        float maxAvailiableHeight = static_cast<float>(textureHeight - box.y);

        // Expand render area downward to fit text if needed
        float renderHeight = std::min(desiredRenderHeight, maxAvailiableHeight);
        ImVec2 renderMax(screenMax.x, screenMin.y + renderHeight);

        // Background covers the actual text area
        ImVec2 uvMax2(static_cast<float>(box.x + box.width) / textureWidth,
                      std::min(1.0f, static_cast<float>(box.y + renderHeight) / textureHeight));

        drawList->AddImage(reinterpret_cast<ImTextureID>(cleanTexture), screenMin, renderMax, uvMin, uvMax2);

        // Center text in expanded area
        float textX = screenMin.x + (static_cast<float>(box.width) - textSize.x) / 2.0f;
        float textY = screenMin.y;

        textX = std::max(textX, screenMin.x + padding);

        // Color
        ImU32 textColor = ChooseTextColor(cleanBackground, box);

        drawList->PushClipRect(screenMin, renderMax, true);
        drawList->AddText(font, fontSize, ImVec2(textX, textY), textColor, line.translatedText.c_str(), nullptr, availableWidth);
        drawList->PopClipRect();
    }
}

void AdaptiveTextRenderer::RenderPreviewText(const cv::Mat &cleanBackground, const ImVec2 &imagePos, const ImVec2 &imageSize,
                                             int imageWidth, int imageHeight, const std::vector<TextLine> &lines)
{

    if (imageWidth <= 0 || imageHeight <= 0 || lines.empty())
    {
        return;
    }

    ImDrawList *drawList = ImGui::GetWindowDrawList();

    ImFont *font = ImGui::GetFont();

    float scaleX = imageSize.x / static_cast<float>(imageWidth);
    float scaleY = imageSize.y / static_cast<float>(imageHeight);

    constexpr float padding = 4.0f;

    for (const auto &line : lines)
    {

        cv::Rect bounds(0, 0, imageWidth, imageHeight);
        cv::Rect box = line.box & bounds;

        if (box.width <= 0 || box.height <= 0)
        {
            continue;
        }

        ImVec2 screenMin(imagePos.x + box.x * scaleX, imagePos.y + box.y * scaleY);
        ImVec2 screenMax(imagePos.x + (box.x + box.width) * scaleX, imagePos.y + (box.y + box.height) * scaleY);

        // Debug Frame
        drawList->AddRect(screenMin, screenMax, IM_COL32(255, 0, 0, 255), 0.0f, 0, 2.0f);
        if (line.translatedText.empty())
        {
            continue;
        }

        float scaledWidth = box.width * scaleX;
        float scaledHeight = box.height * scaleY;

        float fontSize = FindFontSize(font, line.translatedText, scaledWidth, scaledHeight);

        float avaliableWidth = std::max(1.0f, scaledWidth - padding * 2.0f);

        ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, avaliableWidth, line.translatedText.c_str());

        float textX = screenMin.x + (scaledWidth - textSize.x) / 2.0f;
        float textY = screenMin.y + (scaledHeight - textSize.y) / 2.0f;

        textX = std::max(textX, screenMin.x + padding);
        textY = std::max(textY, screenMin.y + padding);

        ImU32 textColor = ChooseTextColor(cleanBackground, box);

        drawList->AddText(font, fontSize, ImVec2(textX, textY), textColor, line.translatedText.c_str(), nullptr, avaliableWidth);
    }
}
