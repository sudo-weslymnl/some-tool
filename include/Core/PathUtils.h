#pragma once

#include <filesystem>
#include <string>

namespace Core {
    // Paths are stored in the application as UTF-8 strings.
    std::filesystem::path PathFromUtf8(const std::string& value);
    std::string PathToUtf8(const std::filesystem::path& value);
}
