#pragma once

#include <filesystem>
#include <string>

namespace Core {

    std::filesystem::path PathFromUtf8(const std::string& value);
    std::string PathToUtf8(const std::filesystem::path& value);
}
