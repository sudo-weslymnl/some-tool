#pragma once

#include <string>
#include <vector>

namespace PdfConverter {
    void RefreshDependencyStatus();
    bool IsGhostscriptAvailable();
    bool IsPopplerToolAvailable(const std::string& executableName);
    std::string PopplerInstallLocation();
    bool DependencyInstallSupported();
    std::string DependencyInstallHint();

    void DownloadPoppler();
    void DownloadGhostscriptInstaller();

    void CompressPdf(const std::string& inputPath, const std::string& outputDir,
                     const std::string& preset = "/ebook");
    void ExtractImages(const std::string& inputPath, const std::string& outputDir);
    void ExtractText(const std::string& inputPath, const std::string& outputDir);
    void ShowPdfInfo(const std::string& inputPath, const std::string& outputDir);
    void SplitPdfPages(const std::string& inputPath, const std::string& outputDir);
    void RenderPdfToPng(const std::string& inputPath, const std::string& outputDir, int dpi);
    void MergePdfs(const std::vector<std::string>& inputPaths, const std::string& outputDir);
}
