#pragma once
#include <string>

namespace PdfConverter {
    // preset must be one of /screen, /ebook, /printer, or /prepress.
    void CompressPdf(const std::string& inputPath, const std::string& outputDir,
                     const std::string& preset = "/ebook");
    void ExtractImages(const std::string& inputPath, const std::string& outputDir);
}
