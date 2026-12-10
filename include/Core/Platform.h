#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Core {
    std::filesystem::path ExecutableDirectory();
    void UseExecutableDirectoryAsWorkingDirectory();

    std::string YtDlpExecutable();
    std::string FFmpegExecutable();
    std::string FfprobeExecutable();
    std::string GhostscriptExecutable();
    std::string PopplerExecutable(const std::string& baseName);

    bool OpenWithDefaultApplication(const std::filesystem::path& path);
    std::string ChooseFile(const std::string& title, bool pdfOnly);
    std::string ChooseFolder(const std::string& title);
    bool LaunchDetached(const std::vector<std::string>& args);
}
