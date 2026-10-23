#include "Core/Settings.h"
#include "Core/PathUtils.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

Settings& Settings::getInstance() {
    static Settings instance;
    return instance;
}

namespace {
    std::string trim(const std::string& value) {
        const size_t begin = value.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) return {};
        const size_t end = value.find_last_not_of(" \t\r\n");
        return value.substr(begin, end - begin + 1);
    }

    bool parseBool(const std::string& value, bool fallback) {
        if (value == "1" || value == "true" || value == "yes") return true;
        if (value == "0" || value == "false" || value == "no") return false;
        return fallback;
    }
}

bool Settings::load() {
    const auto configPath = Core::PathFromUtf8("settings.ini");
    std::ifstream input(configPath, std::ios::binary);
    if (!input) return false; // Defaults remain active on first launch.

    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = trim(line.substr(0, equals));
        const std::string value = line.substr(equals + 1);

        if (key == "outputDirectory") {
            if (!trim(value).empty()) outputDirectory = trim(value);
        } else if (key == "darkMode") {
            darkMode = parseBool(trim(value), darkMode);
        } else if (key == "checkForUpdatesOnStartup") {
            checkForUpdatesOnStartup = parseBool(trim(value), checkForUpdatesOnStartup);
        } else if (key == "minimizeToTray") {
            minimizeToTray = parseBool(trim(value), minimizeToTray);
        } else if (key == "threadLimit") {
            try { threadLimit = std::clamp(std::stoi(trim(value)), 1, 4); }
            catch (...) { /* Keep the default if the file is malformed. */ }
        } else if (key == "language") {
            const std::string selected = trim(value);
            language = (selected == "id-ID") ? "id-ID" : "en-US";
        }
    }
    threadLimit = std::clamp(threadLimit, 1, 4);
    return true;
}

bool Settings::save() const {
    const auto configPath = Core::PathFromUtf8("settings.ini");
    const auto tempPath = Core::PathFromUtf8("settings.ini.tmp");
    {
        std::ofstream output(tempPath, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output << "# All In One Tool by A3V settings\n";
        output << "outputDirectory=" << outputDirectory << '\n';
        output << "darkMode=" << (darkMode ? "1" : "0") << '\n';
        output << "checkForUpdatesOnStartup=" << (checkForUpdatesOnStartup ? "1" : "0") << '\n';
        output << "minimizeToTray=" << (minimizeToTray ? "1" : "0") << '\n';
        output << "threadLimit=" << std::clamp(threadLimit, 1, 4) << '\n';
        output << "language=" << ((language == "id-ID") ? "id-ID" : "en-US") << '\n';
        output.flush();
        if (!output) return false;
    }

    std::error_code ec;
    std::filesystem::rename(tempPath, configPath, ec);
    if (!ec) return true;

    // Windows rename does not replace an existing destination; keep a best-effort fallback.
    ec.clear();
    std::filesystem::remove(configPath, ec);
    ec.clear();
    std::filesystem::rename(tempPath, configPath, ec);
    if (ec) {
        std::filesystem::remove(tempPath, ec);
        return false;
    }
    return true;
}
