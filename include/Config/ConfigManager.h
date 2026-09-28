#pragma once

#include <string>

class ConfigManager {
public:

    static bool Load(const std::string& path);

    static std::string Get(const std::string& key);

private:
    static std::string Trim(const std::string& value);
};
