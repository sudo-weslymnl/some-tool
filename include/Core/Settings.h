#pragma once

#include <string>

class Settings {
public:
    static Settings& getInstance();

    std::string outputDirectory = "downloads";
    bool darkMode = true;
    bool checkForUpdatesOnStartup = true;
    bool minimizeToTray = false;
    int threadLimit = 2;
    std::string language = "en-US"; // en-US (default) or id-ID

    // Reads/writes settings.ini beside the executable (the app sets its working directory there).
    bool load();
    bool save() const;

private:
    Settings() = default;
    ~Settings() = default;
};
