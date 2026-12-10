#include "Modules/PdfConverter.h"
#include "Core/PathUtils.h"
#include "Core/Platform.h"
#include "Core/ProcessUtils.h"
#include "Core/TaskManager.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif

namespace PdfConverter {
    namespace {
        std::mutex g_dependencyCacheMutex;
        bool g_dependencyCacheReady = false;
        bool g_ghostscriptCached = false;
        bool g_popplerCacheScanned = false;
        std::map<std::string, bool> g_popplerCache;

        std::filesystem::path PopplerRoot() {
            return Core::ExecutableDirectory() / "tools" / "poppler";
        }

        bool IsExecutableFile(const std::filesystem::path& path) {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec) || ec) return false;
#if defined(_WIN32)
            return true;
#else
            return access(path.c_str(), X_OK) == 0;
#endif
        }

        std::filesystem::path SearchToolIn(const std::filesystem::path& root,
                                           const std::string& name) {
            std::error_code ec;
            if (!std::filesystem::exists(root, ec) || ec) return {};
            const std::filesystem::path fileName = Core::PathFromUtf8(name);
            const std::filesystem::path likely[] = {
                root / fileName,
                root / "Library" / "bin" / fileName,
                root / "bin" / fileName,
                root / "poppler" / "Library" / "bin" / fileName
            };
            for (const auto& candidate : likely) {
                if (IsExecutableFile(candidate)) return candidate;
            }

            std::filesystem::recursive_directory_iterator iterator(root,
                std::filesystem::directory_options::skip_permission_denied, ec), end;
            for (; iterator != end; iterator.increment(ec)) {
                if (ec) {
                    ec.clear();
                    continue;
                }
                if (iterator->is_regular_file(ec) && !ec && iterator->path().filename() == fileName) {
                    return iterator->path();
                }
            }
            return {};
        }

        std::filesystem::path ResolveBySearchPath(const std::string& name) {
            if (name.empty()) return {};
#if defined(_WIN32)
            const std::wstring wideName = Core::PathFromUtf8(name).wstring();
            wchar_t found[32768] = {};
            const DWORD length = SearchPathW(nullptr, wideName.c_str(), nullptr,
                static_cast<DWORD>(std::size(found)), found, nullptr);
            if (length > 0 && length < std::size(found)) return std::filesystem::path(found);
            return {};
#else
            if (name.find('/') != std::string::npos) {
                const auto direct = Core::PathFromUtf8(name);
                return IsExecutableFile(direct) ? direct : std::filesystem::path{};
            }

            const auto local = Core::ExecutableDirectory() / name;
            if (IsExecutableFile(local)) return local;

            const char* pathValue = std::getenv("PATH");
            if (!pathValue) return {};
            std::string paths(pathValue);
            size_t start = 0;
            while (start <= paths.size()) {
                const size_t separator = paths.find(':', start);
                const std::string directory = paths.substr(start,
                    separator == std::string::npos ? std::string::npos : separator - start);
                if (!directory.empty()) {
                    const auto candidate = std::filesystem::path(directory) / name;
                    if (IsExecutableFile(candidate)) return candidate;
                }
                if (separator == std::string::npos) break;
                start = separator + 1;
            }
            return {};
#endif
        }

        std::filesystem::path ResolveGhostscript() {
#if defined(_WIN32)
            auto found = ResolveBySearchPath("gswin64c.exe");
            if (!found.empty()) return found;
            found = ResolveBySearchPath("gswin32c.exe");
            if (!found.empty()) return found;

            wchar_t programFiles[32768] = {};
            const DWORD length = GetEnvironmentVariableW(L"ProgramFiles", programFiles,
                static_cast<DWORD>(std::size(programFiles)));
            if (length > 0 && length < std::size(programFiles)) {
                const auto root = std::filesystem::path(programFiles) / "gs";
                std::error_code ec;
                if (std::filesystem::exists(root, ec) && !ec) {
                    for (std::filesystem::directory_iterator iterator(root, ec), end;
                         iterator != end && !ec; iterator.increment(ec)) {
                        if (!iterator->is_directory(ec) || ec) continue;
                        auto candidate = iterator->path() / "bin" / "gswin64c.exe";
                        if (IsExecutableFile(candidate)) return candidate;
                        candidate = iterator->path() / "bin" / "gswin32c.exe";
                        if (IsExecutableFile(candidate)) return candidate;
                    }
                }
            }
            return {};
#else
            return ResolveBySearchPath(Core::GhostscriptExecutable());
#endif
        }

        void EnsurePopplerStatusCache() {
            {
                std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
                if (g_popplerCacheScanned) return;
                g_popplerCacheScanned = true;
            }

            const std::vector<std::string> knownTools = {
                Core::PopplerExecutable("pdfimages"),
                Core::PopplerExecutable("pdfunite"),
                Core::PopplerExecutable("pdftotext"),
                Core::PopplerExecutable("pdfinfo"),
                Core::PopplerExecutable("pdfseparate"),
                Core::PopplerExecutable("pdftoppm")
            };
            std::map<std::string, bool> found;
            for (const auto& tool : knownTools) {
                found[tool] = !ResolveBySearchPath(tool).empty();
            }

            const auto root = PopplerRoot();
            std::error_code ec;
            if (std::filesystem::exists(root, ec) && !ec) {
                std::filesystem::recursive_directory_iterator iterator(root,
                    std::filesystem::directory_options::skip_permission_denied, ec), end;
                for (; iterator != end; iterator.increment(ec)) {
                    if (ec) {
                        ec.clear();
                        continue;
                    }
                    if (!iterator->is_regular_file(ec) || ec) {
                        ec.clear();
                        continue;
                    }
                    const std::string fileName = Core::PathToUtf8(iterator->path().filename());
                    const auto entry = found.find(fileName);
                    if (entry != found.end()) entry->second = true;
                }
            }

            std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
            for (const auto& item : found) g_popplerCache[item.first] = item.second;
        }

        bool IsActiveStatus(const std::string& status) {
            return status == "Queued" || status == "Running" || status == "Cancelling";
        }

        void EnqueueFailed(const std::string& taskName, const std::string& reason) {
            TaskManager::getInstance().enqueueTask(taskName, [reason](int taskId) {
                TaskManager::getInstance().appendTaskLog(taskId, reason);
                TaskManager::getInstance().updateTaskStatus(taskId, "Failed");
            });
        }

        bool PreparePaths(const std::string& inputUtf8, const std::string& outputDirUtf8,
                          std::filesystem::path& input, std::filesystem::path& outputDir,
                          const std::string& taskName) {
            if (inputUtf8.empty() || outputDirUtf8.empty()) {
                EnqueueFailed(taskName, "Select a PDF file and output folder first.");
                return false;
            }
            input = Core::PathFromUtf8(inputUtf8);
            outputDir = Core::PathFromUtf8(outputDirUtf8) / "PDF_Tools";
            std::error_code ec;
            if (!std::filesystem::is_regular_file(input, ec) || ec) {
                EnqueueFailed(taskName, "PDF file was not found or could not be read.");
                return false;
            }
            std::filesystem::create_directories(outputDir, ec);
            if (ec) {
                EnqueueFailed(taskName, "Failed to create PDF output folder: " + ec.message());
                return false;
            }
            return true;
        }

        std::pair<std::string, std::filesystem::path> MakeUniqueActiveTarget(
            const std::string& baseTaskName, const std::filesystem::path& baseOutputPath) {
            const auto tasks = TaskManager::getInstance().getTasks();
            const auto nameIsActive = [&tasks](const std::string& name) {
                for (const auto& task : tasks) {
                    if (task.name == name && IsActiveStatus(task.status)) return true;
                }
                return false;
            };
            std::error_code ec;
            const bool baseExists = std::filesystem::exists(baseOutputPath, ec) && !ec;
            if (!nameIsActive(baseTaskName) && !baseExists) return {baseTaskName, baseOutputPath};

            const std::string baseStem = Core::PathToUtf8(baseOutputPath.stem());
            const std::string extension = Core::PathToUtf8(baseOutputPath.extension());
            for (int suffix = 2; suffix < 100000; ++suffix) {
                const std::string candidateName = baseTaskName + " (" + std::to_string(suffix) + ")";
                if (nameIsActive(candidateName)) continue;
                const auto candidatePath = baseOutputPath.parent_path() /
                    Core::PathFromUtf8(baseStem + " (" + std::to_string(suffix) + ")" + extension);
                ec.clear();
                if (std::filesystem::exists(candidatePath, ec) && !ec) continue;
                return {candidateName, candidatePath};
            }
            return {baseTaskName + " (unique)", baseOutputPath};
        }

        void ReportProcessResult(int taskId, int result, const std::string& toolName) {
            auto& tasks = TaskManager::getInstance();
            if (result == 0) {
                tasks.setTaskProgress(taskId, 100);
                tasks.updateTaskStatus(taskId, "Completed");
            } else if (result == -2) {
                tasks.appendTaskLog(taskId, "PDF operation cancelled by user.");
                tasks.updateTaskStatus(taskId, "Cancelled");
            } else {
                if (result == -1) {
                    tasks.appendTaskLog(taskId, "Failed to run " + toolName +
                        ". Install the dependency from Settings, then refresh the status.");
                } else {
                    tasks.appendTaskLog(taskId, toolName + " exited with code " +
                        std::to_string(result) + ".");
                }
                tasks.updateTaskStatus(taskId, "Failed");
            }
        }

        std::string PopplerExeOrName(const std::string& name) {
            const auto local = SearchToolIn(PopplerRoot(), name);
            return local.empty() ? name : Core::PathToUtf8(local);
        }

#if defined(_WIN32)
        void RunPowerShellTask(const std::string& taskName, const std::string& script) {
            TaskManager::getInstance().enqueueTask(taskName, [script](int taskId) {
                auto& tasks = TaskManager::getInstance();
                tasks.setTaskProgress(taskId, 2);
                const int result = Core::RunProcessCapture(
                    {"powershell.exe", "-NoLogo", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", script},
                    [taskId](const std::string& line) {
                        auto& instance = TaskManager::getInstance();
                        instance.appendTaskLog(taskId, line);
                        if (line.rfind("A3V_PROGRESS:", 0) == 0) {
                            const size_t separator = line.find(':', 13);
                            if (separator != std::string::npos) {
                                try {
                                    const int percent = std::stoi(line.substr(13, separator - 13));
                                    instance.setTaskProgress(taskId, percent);
                                    instance.setTaskProgressInfo(taskId, line.substr(separator + 1));
                                } catch (...) {}
                            }
                        }
                    }, taskId);
                ReportProcessResult(taskId, result, "PowerShell dependency installer");
            });
        }

        std::string PopplerInstallScript() {
            return R"PS(
$ErrorActionPreference='Stop'
$ProgressPreference='SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
$tools=Join-Path (Get-Location).Path 'tools'
New-Item -ItemType Directory -Force -Path $tools | Out-Null
$api='https://api.github.com/repos/oschwartz10612/poppler-windows/releases/latest'
Write-Output 'A3V_PROGRESS:10:Searching for the latest Poppler release'
$release=Invoke-RestMethod -Uri $api -Headers @{'User-Agent'='AllInOneTool-A3V'}
$asset=$release.assets | Where-Object { $_.name -match '^Release-.*\.zip$' } | Select-Object -First 1
if(-not $asset){throw 'Windows Poppler ZIP was not found in the latest release.'}
$tmp=Join-Path $tools ('poppler-stage-'+[guid]::NewGuid().ToString('N'))
$zip=Join-Path $tmp 'poppler.zip'
$stage=Join-Path $tmp 'extract'
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Write-Output ('Downloading '+$asset.name)
Write-Output 'A3V_PROGRESS:25:Downloading the Poppler package'
Invoke-WebRequest -UseBasicParsing -Uri $asset.browser_download_url -OutFile $zip -Headers @{'User-Agent'='AllInOneTool-A3V'}
if($asset.digest -and $asset.digest.StartsWith('sha256:')){
    $expected=$asset.digest.Substring(7)
    $actual=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    if($actual -ne $expected.ToLowerInvariant()){throw 'Poppler SHA-256 hash mismatch; the archive was rejected.'}
}
Write-Output 'A3V_PROGRESS:75:Extracting and verifying the package'
Expand-Archive -LiteralPath $zip -DestinationPath $stage -Force
$tool=Get-ChildItem -LiteralPath $stage -Filter 'pdfimages.exe' -File -Recurse | Select-Object -First 1
if(-not $tool){throw 'The package was downloaded, but pdfimages.exe was not found after extraction.'}
$target=Join-Path $tools 'poppler'
$backup=Join-Path $tools ('poppler-backup-'+[guid]::NewGuid().ToString('N'))
if(Test-Path -LiteralPath $target){Move-Item -LiteralPath $target -Destination $backup}
try {
    Move-Item -LiteralPath $stage -Destination $target
    if(Test-Path -LiteralPath $backup){Remove-Item -LiteralPath $backup -Recurse -Force}
} catch {
    if((Test-Path -LiteralPath $backup) -and -not (Test-Path -LiteralPath $target)){
        Move-Item -LiteralPath $backup -Destination $target
    }
    throw
}
Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
Write-Output ('A3V_PROGRESS:100:Poppler was successfully installed in '+$target)
)PS";
        }

        std::string GhostscriptDownloadScript() {
            return R"PS(
$ErrorActionPreference='Stop'
$ProgressPreference='SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
$tools=Join-Path (Get-Location).Path 'tools\Ghostscript'
New-Item -ItemType Directory -Force -Path $tools | Out-Null
$api='https://api.github.com/repos/ArtifexSoftware/ghostpdl-downloads/releases/latest'
Write-Output 'A3V_PROGRESS:10:Searching for the official Ghostscript installer'
$release=Invoke-RestMethod -Uri $api -Headers @{'User-Agent'='AllInOneTool-A3V'}
$asset=$release.assets | Where-Object { $_.name -match '^gs[0-9]+w64\.exe$' } | Select-Object -First 1
if(-not $asset){throw 'The 64-bit Ghostscript installer was not found in the latest official release.'}
$dest=Join-Path $tools $asset.name
$tmp=$dest+'.download'
Write-Output ('Downloading '+$asset.name)
Write-Output 'A3V_PROGRESS:25:Downloading the Ghostscript installer'
Invoke-WebRequest -UseBasicParsing -Uri $asset.browser_download_url -OutFile $tmp -Headers @{'User-Agent'='AllInOneTool-A3V'}
if($asset.digest -and $asset.digest.StartsWith('sha256:')){
    $expected=$asset.digest.Substring(7)
    $actual=(Get-FileHash -LiteralPath $tmp -Algorithm SHA256).Hash.ToLowerInvariant()
    if($actual -ne $expected.ToLowerInvariant()){
        Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue
        throw 'Ghostscript SHA-256 hash mismatch; the installer was rejected.'
    }
}
Move-Item -LiteralPath $tmp -Destination $dest -Force
Write-Output 'A3V_PROGRESS:85:Installer download complete; opening the setup wizard'
Start-Process -FilePath $dest -WindowStyle Normal
Write-Output ('Official installer launched: '+$dest)
Write-Output 'Follow the Windows installer wizard. When finished, click Refresh status.'
Write-Output 'A3V_PROGRESS:100:The Ghostscript installer is ready to launch'
)PS";
        }
#else
        void RunDependencyNotice(const std::string& taskName, const std::string& message) {
            TaskManager::getInstance().enqueueTask(taskName, [message](int taskId) {
                TaskManager::getInstance().appendTaskLog(taskId, message);
                TaskManager::getInstance().setTaskProgress(taskId, 100);
                TaskManager::getInstance().updateTaskStatus(taskId, "Completed");
            });
        }
#endif
    }

    void RefreshDependencyStatus() {
        std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
        g_dependencyCacheReady = false;
        g_ghostscriptCached = false;
        g_popplerCacheScanned = false;
        g_popplerCache.clear();
    }

    bool IsGhostscriptAvailable() {
        {
            std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
            if (g_dependencyCacheReady) return g_ghostscriptCached;
        }
        const bool available = !ResolveGhostscript().empty();
        {
            std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
            g_ghostscriptCached = available;
            g_dependencyCacheReady = true;
        }
        return available;
    }

    bool IsPopplerToolAvailable(const std::string& executableName) {
        if (executableName.empty()) return false;
        EnsurePopplerStatusCache();
        {
            std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
            const auto cached = g_popplerCache.find(executableName);
            if (cached != g_popplerCache.end()) return cached->second;
        }

        const bool available = !ResolveBySearchPath(executableName).empty() ||
            !SearchToolIn(PopplerRoot(), executableName).empty();
        {
            std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
            g_popplerCache[executableName] = available;
        }
        return available;
    }

    std::string PopplerInstallLocation() {
        return Core::PathToUtf8(PopplerRoot());
    }

    bool DependencyInstallSupported() {
#if defined(_WIN32)
        return true;
#else
        return false;
#endif
    }

    std::string DependencyInstallHint() {
#if defined(_WIN32)
        return "Download and install the Windows packages from this page.";
#else
        return "Install Poppler and Ghostscript with your package manager. On Arch and CachyOS: sudo pacman -S poppler ghostscript";
#endif
    }

    void DownloadPoppler() {
#if defined(_WIN32)
        RunPowerShellTask("PDF Dependency: Download / Install Poppler", PopplerInstallScript());
#else
        RunDependencyNotice("PDF Dependency: Poppler", DependencyInstallHint());
#endif
    }

    void DownloadGhostscriptInstaller() {
#if defined(_WIN32)
        RunPowerShellTask("PDF Dependency: Download Ghostscript installer", GhostscriptDownloadScript());
#else
        RunDependencyNotice("PDF Dependency: Ghostscript", DependencyInstallHint());
#endif
    }

    void CompressPdf(const std::string& inputPath, const std::string& outputDir,
                     const std::string& preset) {
        const std::string taskName = "PDF Compress: " +
            Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        if (preset != "/screen" && preset != "/ebook" && preset != "/printer" && preset != "/prepress") {
            EnqueueFailed(taskName, "Invalid compression preset.");
            return;
        }
        std::filesystem::path input;
        std::filesystem::path outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto baseOutputPath = outputRoot /
            Core::PathFromUtf8("compressed_" + Core::PathToUtf8(input.filename()));
        auto [uniqueTaskName, outputPath] = MakeUniqueActiveTarget(taskName, baseOutputPath);
        const auto ghostscript = ResolveGhostscript();
        if (ghostscript.empty()) {
            EnqueueFailed(taskName,
                "Ghostscript was not found. Install it with your package manager or Settings > PDF Dependencies.");
            return;
        }
        const std::string inputString = Core::PathToUtf8(input);
        const std::string outputString = Core::PathToUtf8(outputPath);
        const std::string executable = Core::PathToUtf8(ghostscript);
        TaskManager::getInstance().enqueueTask(uniqueTaskName,
            [inputString, outputString, preset, executable](int taskId) {
                const int result = Core::RunProcessCapture({executable, "-sDEVICE=pdfwrite",
                    "-dCompatibilityLevel=1.4", "-dPDFSETTINGS=" + preset, "-dNOPAUSE",
                    "-dQUIET", "-dBATCH", "-sOutputFile=" + outputString, inputString},
                    [taskId](const std::string& line) {
                        TaskManager::getInstance().appendTaskLog(taskId, line);
                    }, taskId);
                ReportProcessResult(taskId, result, "Ghostscript");
            });
    }

    void ExtractImages(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Extract Images: " +
            Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input;
        std::filesystem::path outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto runStamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto basePrefixPath = outputRoot /
            Core::PathFromUtf8("img_" + Core::PathToUtf8(input.stem()) + "_" + std::to_string(runStamp));
        auto [uniqueTaskName, prefixPath] = MakeUniqueActiveTarget(taskName, basePrefixPath);
        const std::string inputString = Core::PathToUtf8(input);
        const std::string prefix = Core::PathToUtf8(prefixPath);
        const std::string executable = PopplerExeOrName(Core::PopplerExecutable("pdfimages"));
        TaskManager::getInstance().enqueueTask(uniqueTaskName,
            [inputString, prefix, executable](int taskId) {
                const int result = Core::RunProcessCapture({executable, "-png", inputString, prefix},
                    [taskId](const std::string& line) {
                        TaskManager::getInstance().appendTaskLog(taskId, line);
                    }, taskId);
                ReportProcessResult(taskId, result, "Poppler pdfimages");
            });
    }

    void ExtractText(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Extract Text: " +
            Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input;
        std::filesystem::path outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto base = outputRoot /
            Core::PathFromUtf8("text_" + Core::PathToUtf8(input.stem()) + ".txt");
        auto [name, output] = MakeUniqueActiveTarget(taskName, base);
        const std::string inputString = Core::PathToUtf8(input);
        const std::string outputString = Core::PathToUtf8(output);
        const std::string executable = PopplerExeOrName(Core::PopplerExecutable("pdftotext"));
        TaskManager::getInstance().enqueueTask(name, [inputString, outputString, executable](int taskId) {
            const int result = Core::RunProcessCapture({executable, "-layout", inputString, outputString},
                [taskId](const std::string& line) {
                    TaskManager::getInstance().appendTaskLog(taskId, line);
                }, taskId);
            if (result == 0) {
                TaskManager::getInstance().appendTaskLog(taskId, "Text saved to: " + outputString);
            }
            ReportProcessResult(taskId, result, "Poppler pdftotext");
        });
    }

    void ShowPdfInfo(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Info: " +
            Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input;
        std::filesystem::path outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const std::string inputString = Core::PathToUtf8(input);
        const std::string executable = PopplerExeOrName(Core::PopplerExecutable("pdfinfo"));
        TaskManager::getInstance().enqueueTask(taskName, [inputString, executable](int taskId) {
            const int result = Core::RunProcessCapture({executable, inputString},
                [taskId](const std::string& line) {
                    TaskManager::getInstance().appendTaskLog(taskId, line);
                }, taskId);
            ReportProcessResult(taskId, result, "Poppler pdfinfo");
        });
    }

    void SplitPdfPages(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Split Pages: " +
            Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input;
        std::filesystem::path outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto runStamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto base = outputRoot /
            Core::PathFromUtf8("page_" + Core::PathToUtf8(input.stem()) + "_" + std::to_string(runStamp));
        auto [name, uniquePrefix] = MakeUniqueActiveTarget(taskName, base);
        const std::string inputString = Core::PathToUtf8(input);
        const std::string prefix = Core::PathToUtf8(uniquePrefix) + "_%d.pdf";
        const std::string executable = PopplerExeOrName(Core::PopplerExecutable("pdfseparate"));
        TaskManager::getInstance().enqueueTask(name, [inputString, prefix, executable](int taskId) {
            const int result = Core::RunProcessCapture({executable, inputString, prefix},
                [taskId](const std::string& line) {
                    TaskManager::getInstance().appendTaskLog(taskId, line);
                }, taskId);
            ReportProcessResult(taskId, result, "Poppler pdfseparate");
        });
    }

    void RenderPdfToPng(const std::string& inputPath, const std::string& outputDir, int dpi) {
        const std::string taskName = "PDF Render PNG: " +
            Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        if (dpi < 72 || dpi > 600) {
            EnqueueFailed(taskName, "DPI must be between 72 and 600.");
            return;
        }
        std::filesystem::path input;
        std::filesystem::path outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto runStamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto base = outputRoot /
            Core::PathFromUtf8("render_" + Core::PathToUtf8(input.stem()) + "_" + std::to_string(runStamp));
        auto [name, prefixPath] = MakeUniqueActiveTarget(taskName, base);
        const std::string inputString = Core::PathToUtf8(input);
        const std::string prefix = Core::PathToUtf8(prefixPath);
        const std::string executable = PopplerExeOrName(Core::PopplerExecutable("pdftoppm"));
        TaskManager::getInstance().enqueueTask(name, [inputString, prefix, executable, dpi](int taskId) {
            const int result = Core::RunProcessCapture({executable, "-png", "-r", std::to_string(dpi),
                inputString, prefix},
                [taskId](const std::string& line) {
                    TaskManager::getInstance().appendTaskLog(taskId, line);
                }, taskId);
            ReportProcessResult(taskId, result, "Poppler pdftoppm");
        });
    }

    void MergePdfs(const std::vector<std::string>& inputPaths, const std::string& outputDir) {
        const std::string taskName = "PDF Merge: " + std::to_string(inputPaths.size()) + " files";
        if (inputPaths.size() < 2) {
            EnqueueFailed(taskName, "Select at least two PDF files to merge.");
            return;
        }
        if (outputDir.empty()) {
            EnqueueFailed(taskName, "The output folder has not been configured.");
            return;
        }
        std::vector<std::filesystem::path> inputs;
        for (const auto& raw : inputPaths) {
            std::error_code ec;
            const auto path = Core::PathFromUtf8(raw);
            if (!std::filesystem::is_regular_file(path, ec) || ec) {
                EnqueueFailed(taskName, "File not found: " + raw);
                return;
            }
            inputs.push_back(path);
        }
        auto outputRoot = Core::PathFromUtf8(outputDir) / "PDF_Tools";
        std::error_code ec;
        std::filesystem::create_directories(outputRoot, ec);
        if (ec) {
            EnqueueFailed(taskName, "Failed to create output folder: " + ec.message());
            return;
        }
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto outputPath = outputRoot /
            Core::PathFromUtf8("merged_" + std::to_string(stamp) + ".pdf");
        std::vector<std::string> args = {PopplerExeOrName(Core::PopplerExecutable("pdfunite"))};
        for (const auto& input : inputs) args.push_back(Core::PathToUtf8(input));
        args.push_back(Core::PathToUtf8(outputPath));
        const std::string output = Core::PathToUtf8(outputPath);
        TaskManager::getInstance().enqueueTask(taskName, [args, output](int taskId) {
            const int result = Core::RunProcessCapture(args,
                [taskId](const std::string& line) {
                    TaskManager::getInstance().appendTaskLog(taskId, line);
                }, taskId);
            if (result == 0) {
                TaskManager::getInstance().appendTaskLog(taskId, "Merged PDF saved to: " + output);
            }
            ReportProcessResult(taskId, result, "Poppler pdfunite");
        });
    }
}
