#pragma once 

#include "Translation/ITranslator.h"

#include <string>

class DeepLTranslator : public ITranslator {
public:
    explicit DeepLTranslator(const std::string& apiKey);

    std::string Translate(const std::string& text, const std::string& targetLanguage) override;

private:
    std::string m_apiKey;

    static std::string EscapeJson(const std::string& value);

    static std::string ExtractTranslatedText(const std::string& json);
};
