#include "CV/TextLineBuilder.h"

#include <algorithm>
#include <cmath>

std::vector<TextLine> TextLineBuilder::BuildLines(
    const std::vector<TextRegion>& regions) {
        if (regions.empty()) {
            return {};
        }
    
        std::vector<TextRegion> sorted = regions;

        std::sort(sorted.begin(), sorted.end(), [](const TextRegion& a, const TextRegion& b) {

            int centerYA = a.box.y + a.box.height / 2;
            int centerYB = b.box.y + b.box.height / 2;
            
            int tolerance = std::max(a.box.height, b.box.height) / 2;

            if (std::abs(centerYA - centerYB) <= tolerance) {
                return a.box.x < b.box.x;
            }

            return centerYA < centerYB;
        }
    );

    std::vector<TextLine> lines;

    for (const auto& region : sorted) {

        int regionCenterY = region.box.y + region.box.height / 2;

        TextLine* targetLine = nullptr;

        for (auto& line : lines) {
            
            int lineCenterY = line.box.y + line.box.height / 2;
            int tolerance = std::max(line.box.height, region.box.height) / 2;

            if (std::abs(regionCenterY - lineCenterY) <= tolerance) {
                targetLine = &line;
                break;
            }
        }

        if (targetLine == nullptr) {

            TextLine newLine;

            newLine.box = region.box;
            newLine.originalText = region.text;
            newLine.confidence = region.confidence;

            lines.push_back(std::move(newLine));
        } else {

            if (!targetLine->originalText.empty()) {
                targetLine->originalText += " ";
            }
            
            targetLine->originalText += region.text;

            targetLine->confidence = (targetLine->confidence + region.confidence) / 2.0f;

            targetLine->box = targetLine->box | region.box;
        }
    }

    return lines;
}
