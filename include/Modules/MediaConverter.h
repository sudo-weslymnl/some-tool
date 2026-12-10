#pragma once
#include <string>

namespace MediaConverter {
    struct ConvertOptions {
        std::string inputPath;
        std::string outputPath;
        std::string targetFormat;
        std::string videoCodec = "libx264";
        std::string audioCodec = "aac";
        std::string videoBitrate = "2M";
        std::string audioBitrate = "192k";
        std::string resolution = "original";
        std::string encoderPreset = "veryfast";
    };

    void ConvertMediaAdvanced(const ConvertOptions& opts);
}
