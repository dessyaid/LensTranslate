#pragma once

#include <string>

class ITranslator {
public:
    virtual ~ITranslator() = default;

    virtual std::string Translate(
        const std::string& text,
        const std::string& targetLanguage
    ) = 0;
};
