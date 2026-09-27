#include "Translation/DeepLTranslator.h"

#include <windows.h>
#include <winhttp.h>

#include <iostream>
#include <vector>

#pragma comment(lib, "winhttp.lib")

DeepLTranslator::DeepLTranslator(const std::string& apiKey) : m_apiKey(apiKey) {}

std::string DeepLTranslator::EscapeJson(const std::string& value) {
    
    std::string result;

    for (char c : value) {
        switch (c) {

            case '\\':
                result += "\\\\";
                break;

            case '"':
                result += "\\\"";
                break;

            case '\n':
                result += "\\n";
                break;

            case '\r':
                result += "\\r";
                break;

            case '\t':
                result += "\\t";
                break;

            default:
                result += c;
                break;
        }
    }

    return result;
}

std::string DeepLTranslator::ExtractTranslatedText(const std::string& json) {

    const std::string key = "\"text\":";

    size_t start = json.find(key);

    if (start == std::string::npos) {
        return {};
    }

    start += key.length();

    while (start < json.size() && json[start] != '"') ++start;
    if (start >= json.size()) return {};
    ++start;

    std::string result;
    bool escaped = false;

    for (size_t i = start; i < json.size(); ++i) {
        
        char c = json[i];

        if (escaped) {

            switch (c) {

                case '"':
                    result += '"';
                    break;

                case '\\':
                    result += '\\';
                    break;

                case 'n':
                    result += '\n';
                    break;
                
                case 'r':
                    result += '\r';
                    break;

                case 't':
                    result += '\t';
                    break;

                default:
                    result += c;
                    break;
            }

            escaped = false;
            continue;
        }

        if (c == '\\') {
            escaped = true;
            continue;
        }

        if (c == '"') {
            break;
        }

        result += c;
    }

    return result;
}

std::string DeepLTranslator::Translate(const std::string& text, const std::string& targetLanguage) {

    if (text.empty()) {
        return {};
    }

    HINTERNET session = WinHttpOpen(L"LensTranslate/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);

    if (!session) {
        return {};
    }
    
    HINTERNET connection = WinHttpConnect(session, L"api-free.deepl.com", INTERNET_DEFAULT_HTTPS_PORT, 0);

    if (!connection) {

        WinHttpCloseHandle(session);
        return {};
    }

    HINTERNET request = WinHttpOpenRequest(connection, L"POST", L"/v2/translate", nullptr,
    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);

    if (!request) {

        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);

        return {};
    }

    //body
    std::string body = "{"
        "\"text\":[\"" + EscapeJson(text) + "\"],"
        "\"target_lang\":\"" + targetLanguage + "\""
        "}";
    
    //auth
    std::string auth = "Authorization: DeepL-Auth-Key " + m_apiKey;

    int wideLength = MultiByteToWideChar(CP_UTF8, 0, auth.c_str(), static_cast<int>(auth.size()), nullptr, 0);

    std::wstring wideAuth (wideLength, L'\0');

    MultiByteToWideChar(CP_UTF8, 0, auth.c_str(), static_cast<int>(auth.size()), wideAuth.data(), wideLength);

    std::wstring headers = wideAuth + L"\r\nContent-Type: application/json\r\n";

    BOOL success = WinHttpSendRequest(request, headers.c_str(), -1L, 
        (LPVOID)body.data(), static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
    
    if (success) {
        success = WinHttpReceiveResponse(request, nullptr);
    }

    std::string response;

    if (success) {

        DWORD available = 0;

        do {

            available = 0;

            if (!WinHttpQueryDataAvailable(request, &available)) {
                break;
            }

            if (available == 0) {
                break;
            }

            std::vector<char> buffer(
                available + 1
            );

            DWORD downloaded = 0;

            if (!WinHttpReadData(request, buffer.data(), available, &downloaded)) {
                break;
            }

            response.append(buffer.data(), downloaded);
            
        } while (available > 0);
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);

    return ExtractTranslatedText(response);
    
}
