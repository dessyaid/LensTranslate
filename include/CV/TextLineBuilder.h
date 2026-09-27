#pragma once

#include "CV/ITextDetector.h"
#include "CV/TextLine.h"

#include <vector>

class TextLineBuilder {
public:
    static std::vector<TextLine> BuildLines(
        const std::vector<TextRegion>& regions
    ); 
};
