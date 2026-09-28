#include "Config/ConfigManager.h"

#include <fstream>
#include <unordered_map>
#include <algorithm>
#include <cctype>

namespace {

    std::unordered_map<std::string, std::string> g_config;

}

std::string ConfigManager::Trim(const std::string& value) {

    auto start = std::find_if(value.begin(), value.end(), [](unsigned char ch) {
        return !std::isspace(ch);
    });

    auto end = std::find_if(value.rbegin(), value.rend(), [](unsigned char ch) {
        return !std::isspace(ch);
    }).base();

    if (start >= end) {
        return {};
    }

    return std::string(start, end);
}

bool ConfigManager::Load(const std::string& path) {
    
    std::ifstream file(path);

    if (!file.is_open()) {
        return false;
    }

    g_config.clear();

    std::string line;

    while (std::getline(file, line)) {

        line = Trim(line);

        if (line.empty()) {
            continue;
        }

        if (line[0] == '#' || line[0] == ';') {
            continue;
        }

        size_t separator = line.find('=');

        if (separator == std::string::npos) {
            continue;
        }

        std::string key = Trim(line.substr(0, separator));

        std::string value = Trim(line.substr(separator + 1));

        if (!key.empty()) {
            g_config[key] = value;
        }
    }

    return true;
}


std::string ConfigManager::Get(const std::string& key) {
    auto it = g_config.find(key);

    if (it == g_config.end()) {
        return {};
    }

    return it -> second;
}
