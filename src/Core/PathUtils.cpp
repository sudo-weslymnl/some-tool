#include "Core/PathUtils.h"

namespace Core {
    std::filesystem::path PathFromUtf8(const std::string& value) {
#if defined(__cpp_lib_char8_t)
        const auto* first = reinterpret_cast<const char8_t*>(value.data());
        return std::filesystem::path(std::u8string(first, first + value.size()));
#else
        return std::filesystem::u8path(value);
#endif
    }

    std::string PathToUtf8(const std::filesystem::path& value) {
#if defined(__cpp_lib_char8_t)
        const std::u8string encoded = value.u8string();
        return std::string(reinterpret_cast<const char*>(encoded.data()), encoded.size());
#else
        return value.u8string();
#endif
    }
}
