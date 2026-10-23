#include "Modules/PdfConverter.h"
#include "Core/PathUtils.h"
#include "Core/ProcessUtils.h"
#include "Core/TaskManager.h"

#include <algorithm>
#include <chrono>
#include <cwchar>
#include <iterator>
#include <map>
#include <mutex>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#include <windows.h>

namespace PdfConverter {
    namespace {
        std::mutex g_dependencyCacheMutex;
        bool g_dependencyCacheReady = false;
        bool g_ghostscriptCached = false;
        bool g_popplerCacheScanned = false;
        std::map<std::string, bool> g_popplerCache;

        std::filesystem::path ExecutableDirectory() {
            wchar_t buffer[32768] = {};
            const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
            if (length == 0 || length >= std::size(buffer)) return std::filesystem::current_path();
            return std::filesystem::path(buffer).parent_path();
        }

        std::filesystem::path PopplerRoot() {
            return ExecutableDirectory() / L"tools" / L"poppler";
        }

        std::filesystem::path SearchToolIn(const std::filesystem::path& root, const std::wstring& name) {
            std::error_code ec;
            if (!std::filesystem::exists(root, ec) || ec) return {};
            const std::filesystem::path likely[] = {
                root / name,
                root / L"Library" / L"bin" / name,
                root / L"bin" / name,
                root / L"poppler" / L"Library" / L"bin" / name
            };
            for (const auto& item : likely) {
                ec.clear();
                if (std::filesystem::is_regular_file(item, ec) && !ec) return item;
            }
            std::filesystem::recursive_directory_iterator it(root,
                std::filesystem::directory_options::skip_permission_denied, ec), end;
            for (; it != end; it.increment(ec)) {
                if (ec) { ec.clear(); continue; }
                if (it->is_regular_file(ec) && !ec && it->path().filename() == std::filesystem::path(name))
                    return it->path();
            }
            return {};
        }

        std::filesystem::path ResolveBySearchPath(const wchar_t* name) {
            wchar_t found[32768] = {};
            const DWORD length = SearchPathW(nullptr, name, nullptr,
                static_cast<DWORD>(std::size(found)), found, nullptr);
            if (length > 0 && length < std::size(found)) return std::filesystem::path(found);
            return {};
        }

        std::filesystem::path ResolveGhostscript() {
            auto fromPath = ResolveBySearchPath(L"gswin64c.exe");
            if (!fromPath.empty()) return fromPath;
            fromPath = ResolveBySearchPath(L"gswin32c.exe");
            if (!fromPath.empty()) return fromPath;

            wchar_t programFiles[32768] = {};
            const DWORD n = GetEnvironmentVariableW(L"ProgramFiles", programFiles,
                static_cast<DWORD>(std::size(programFiles)));
            if (n > 0 && n < std::size(programFiles)) {
                for (const auto& root : {std::filesystem::path(programFiles) / L"gs"}) {
                    std::error_code ec;
                    if (!std::filesystem::exists(root, ec) || ec) continue;
                    for (std::filesystem::directory_iterator it(root, ec), end; it != end && !ec; it.increment(ec)) {
                        if (!it->is_directory(ec) || ec) continue;
                        auto candidate = it->path() / L"bin" / L"gswin64c.exe";
                        if (std::filesystem::is_regular_file(candidate, ec) && !ec) return candidate;
                        ec.clear();
                        candidate = it->path() / L"bin" / L"gswin32c.exe";
                        if (std::filesystem::is_regular_file(candidate, ec) && !ec) return candidate;
                        ec.clear();
                    }
                }
            }
            return {};
        }

        void EnsurePopplerStatusCache() {
            {
                std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
                if (g_popplerCacheScanned) return;
                g_popplerCacheScanned = true;
            }

            const std::vector<std::string> knownTools = {
                "pdfimages.exe", "pdfunite.exe", "pdftotext.exe", "pdfinfo.exe", "pdfseparate.exe", "pdftoppm.exe"
            };
            std::map<std::string, bool> found;
            for (const auto& tool : knownTools) {
                const auto name = Core::PathFromUtf8(tool);
                found[tool] = !ResolveBySearchPath(name.c_str()).empty();
            }

            const auto root = PopplerRoot();
            std::error_code ec;
            if (std::filesystem::exists(root, ec) && !ec) {
                std::filesystem::recursive_directory_iterator it(root,
                    std::filesystem::directory_options::skip_permission_denied, ec), end;
                for (; it != end; it.increment(ec)) {
                    if (ec) { ec.clear(); continue; }
                    const bool regular = it->is_regular_file(ec);
                    if (ec) { ec.clear(); continue; }
                    if (!regular) continue;
                    const std::string fileName = Core::PathToUtf8(it->path().filename());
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
            outputDir = Core::PathFromUtf8(outputDirUtf8) / L"PDF_Tools";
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
                    tasks.appendTaskLog(taskId, "Failed to run " + toolName + ". Install the dependency from Settings, then refresh the status.");
                } else {
                    tasks.appendTaskLog(taskId, toolName + " exited with code " + std::to_string(result) + ".");
                }
                tasks.updateTaskStatus(taskId, "Failed");
            }
        }

        std::string PopplerExeOrName(const wchar_t* name) {
            const auto local = SearchToolIn(PopplerRoot(), name);
            return local.empty() ? Core::PathToUtf8(std::filesystem::path(name)) : Core::PathToUtf8(local);
        }

        void RunPowerShellTask(const std::string& taskName, const std::string& script) {
            TaskManager::getInstance().enqueueTask(taskName, [script](int taskId) {
                auto& tm = TaskManager::getInstance();
                tm.setTaskProgress(taskId, 2);
                const int result = Core::RunProcessCapture(
                    {"powershell.exe", "-NoLogo", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", script},
                    [taskId](const std::string& line) {
                        auto& tasks = TaskManager::getInstance();
                        tasks.appendTaskLog(taskId, line);
                        if (line.rfind("A3V_PROGRESS:", 0) == 0) {
                            const size_t separator = line.find(':', 13);
                            if (separator != std::string::npos) {
                                try {
                                    const int percent = std::stoi(line.substr(13, separator - 13));
                                    tasks.setTaskProgress(taskId, percent);
                                    tasks.setTaskProgressInfo(taskId, line.substr(separator + 1));
                                } catch (...) {}
                            }
                        }
                    }, taskId);
                ReportProcessResult(taskId, result, "PowerShell dependency installer");
            });
        }

        std::string PopplerInstallScript() {
            // Uses GitHub's latest-release API and verifies the SHA-256 advertised by the release asset.
            return "$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue'; "
                "[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12; "
                "$tools=Join-Path (Get-Location).Path 'tools'; New-Item -ItemType Directory -Force -Path $tools | Out-Null; "
                "$api='https://api.github.com/repos/oschwartz10612/poppler-windows/releases/latest'; "
                "Write-Output 'A3V_PROGRESS:10:Searching for the latest Poppler release'; "
                "$r=Invoke-RestMethod -Uri $api -Headers @{'User-Agent'='AllInOneTool-A3V'}; "
                "$a=$r.assets | Where-Object { $_.name -match '^Release-.*\\.zip$' } | Select-Object -First 1; "
                "if(-not $a){throw 'Windows Poppler ZIP was not found in the latest release.'}; "
                "$tmp=Join-Path $tools ('poppler-stage-'+[guid]::NewGuid().ToString('N')); "
                "$zip=Join-Path $tmp 'poppler.zip'; $stage=Join-Path $tmp 'extract'; "
                "New-Item -ItemType Directory -Force -Path $stage | Out-Null; "
                "Write-Output ('Downloading '+$a.name); Write-Output 'A3V_PROGRESS:25:Downloading the Poppler package'; "
                "Invoke-WebRequest -UseBasicParsing -Uri $a.browser_download_url -OutFile $zip -Headers @{'User-Agent'='AllInOneTool-A3V'}; "
                "if($a.digest -and $a.digest.StartsWith('sha256:')){$expected=$a.digest.Substring(7);$actual=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant();if($actual -ne $expected.ToLowerInvariant()){throw 'Poppler SHA-256 hash mismatch; the archive was rejected.'}}; "
                "Write-Output 'A3V_PROGRESS:75:Extracting and verifying the package'; Expand-Archive -LiteralPath $zip -DestinationPath $stage -Force; "
                "$tool=Get-ChildItem -LiteralPath $stage -Filter 'pdfimages.exe' -File -Recurse | Select-Object -First 1; "
                "if(-not $tool){throw 'The package was downloaded, but pdfimages.exe was not found after extraction.'}; "
                "$target=Join-Path $tools 'poppler'; $backup=Join-Path $tools ('poppler-backup-'+[guid]::NewGuid().ToString('N')); "
                "if(Test-Path -LiteralPath $target){Move-Item -LiteralPath $target -Destination $backup}; "
                "try {Move-Item -LiteralPath $stage -Destination $target; if(Test-Path -LiteralPath $backup){Remove-Item -LiteralPath $backup -Recurse -Force}} "
                "catch {if((Test-Path -LiteralPath $backup) -and -not (Test-Path -LiteralPath $target)){Move-Item -LiteralPath $backup -Destination $target}; throw}; "
                "Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue; "
                "Write-Output ('A3V_PROGRESS:100:Poppler was successfully installed in '+$target);";
        }

        std::string GhostscriptDownloadScript() {
            // Artifex publishes the Windows installer in its official GhostPDL release repository.
            return "$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue'; "
                "[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12; "
                "$tools=Join-Path (Get-Location).Path 'tools\\Ghostscript'; New-Item -ItemType Directory -Force -Path $tools | Out-Null; "
                "$api='https://api.github.com/repos/ArtifexSoftware/ghostpdl-downloads/releases/latest'; "
                "Write-Output 'A3V_PROGRESS:10:Searching for the official Ghostscript installer'; "
                "$r=Invoke-RestMethod -Uri $api -Headers @{'User-Agent'='AllInOneTool-A3V'}; "
                "$a=$r.assets | Where-Object { $_.name -match '^gs[0-9]+w64\\.exe$' } | Select-Object -First 1; "
                "if(-not $a){throw 'The 64-bit Ghostscript installer was not found in the latest official release.'}; "
                "$dest=Join-Path $tools $a.name; $tmp=$dest+'.download'; "
                "Write-Output ('Downloading '+$a.name); Write-Output 'A3V_PROGRESS:25:Downloading the Ghostscript installer'; "
                "Invoke-WebRequest -UseBasicParsing -Uri $a.browser_download_url -OutFile $tmp -Headers @{'User-Agent'='AllInOneTool-A3V'}; "
                "if($a.digest -and $a.digest.StartsWith('sha256:')){$expected=$a.digest.Substring(7);$actual=(Get-FileHash -LiteralPath $tmp -Algorithm SHA256).Hash.ToLowerInvariant();if($actual -ne $expected.ToLowerInvariant()){Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue;throw 'Ghostscript SHA-256 hash mismatch; the installer was rejected.'}}; "
                "Move-Item -LiteralPath $tmp -Destination $dest -Force; "
                "Write-Output 'A3V_PROGRESS:85:Installer download complete; opening the setup wizard'; "
                "Start-Process -FilePath $dest -WindowStyle Normal; "
                "Write-Output ('Official installer launched: '+$dest); "
                "Write-Output 'Follow the Windows installer wizard. When finished, click Refresh status.'; "
                "Write-Output 'A3V_PROGRESS:100:The Ghostscript installer is ready to launch';";
        }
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
        const std::filesystem::path name = Core::PathFromUtf8(executableName);
        const bool available = !ResolveBySearchPath(name.c_str()).empty() ||
            !SearchToolIn(PopplerRoot(), name.native()).empty();
        {
            std::lock_guard<std::mutex> lock(g_dependencyCacheMutex);
            g_popplerCache[executableName] = available;
        }
        return available;
    }

    std::string PopplerInstallLocation() {
        return Core::PathToUtf8(PopplerRoot());
    }

    void DownloadPoppler() {
        RunPowerShellTask("PDF Dependency: Download / Install Poppler", PopplerInstallScript());
    }

    void DownloadGhostscriptInstaller() {
        RunPowerShellTask("PDF Dependency: Download Ghostscript installer", GhostscriptDownloadScript());
    }

    void CompressPdf(const std::string& inputPath, const std::string& outputDir, const std::string& preset) {
        const std::string taskName = "PDF Compress: " + Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        if (preset != "/screen" && preset != "/ebook" && preset != "/printer" && preset != "/prepress") {
            EnqueueFailed(taskName, "Invalid compression preset."); return;
        }
        std::filesystem::path input, outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto baseOutputPath = outputRoot / Core::PathFromUtf8("compressed_" + Core::PathToUtf8(input.filename()));
        auto [uniqueTaskName, outputPath] = MakeUniqueActiveTarget(taskName, baseOutputPath);
        const auto gs = ResolveGhostscript();
        if (gs.empty()) { EnqueueFailed(taskName, "Ghostscript was not found. Open Settings > PDF Dependencies to download the installer."); return; }
        const std::string in = Core::PathToUtf8(input), out = Core::PathToUtf8(outputPath), exe = Core::PathToUtf8(gs);
        TaskManager::getInstance().enqueueTask(uniqueTaskName, [in, out, preset, exe](int taskId) {
            const int result = Core::RunProcessCapture({exe, "-sDEVICE=pdfwrite", "-dCompatibilityLevel=1.4",
                "-dPDFSETTINGS=" + preset, "-dNOPAUSE", "-dQUIET", "-dBATCH", "-sOutputFile=" + out, in},
                [taskId](const std::string& line) { TaskManager::getInstance().appendTaskLog(taskId, line); }, taskId);
            ReportProcessResult(taskId, result, "Ghostscript");
        });
    }

    void ExtractImages(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Extract Images: " + Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input, outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto runStamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto basePrefixPath = outputRoot / Core::PathFromUtf8("img_" + Core::PathToUtf8(input.stem()) + "_" + std::to_string(runStamp));
        auto [uniqueTaskName, prefixPath] = MakeUniqueActiveTarget(taskName, basePrefixPath);
        const std::string in = Core::PathToUtf8(input), prefix = Core::PathToUtf8(prefixPath);
        const std::string exe = PopplerExeOrName(L"pdfimages.exe");
        TaskManager::getInstance().enqueueTask(uniqueTaskName, [in, prefix, exe](int taskId) {
            const int result = Core::RunProcessCapture({exe, "-png", in, prefix},
                [taskId](const std::string& line) { TaskManager::getInstance().appendTaskLog(taskId, line); }, taskId);
            ReportProcessResult(taskId, result, "Poppler pdfimages");
        });
    }

    void ExtractText(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Extract Text: " + Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input, outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto base = outputRoot / Core::PathFromUtf8("text_" + Core::PathToUtf8(input.stem()) + ".txt");
        auto [name, output] = MakeUniqueActiveTarget(taskName, base);
        const std::string in = Core::PathToUtf8(input), out = Core::PathToUtf8(output), exe = PopplerExeOrName(L"pdftotext.exe");
        TaskManager::getInstance().enqueueTask(name, [in, out, exe](int id) {
            const int result = Core::RunProcessCapture({exe, "-layout", in, out},
                [id](const std::string& line) { TaskManager::getInstance().appendTaskLog(id, line); }, id);
            if (result == 0) TaskManager::getInstance().appendTaskLog(id, "Text saved to: " + out);
            ReportProcessResult(id, result, "Poppler pdftotext");
        });
    }

    void ShowPdfInfo(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Info: " + Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input, outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const std::string in = Core::PathToUtf8(input), exe = PopplerExeOrName(L"pdfinfo.exe");
        TaskManager::getInstance().enqueueTask(taskName, [in, exe](int id) {
            const int result = Core::RunProcessCapture({exe, in},
                [id](const std::string& line) { TaskManager::getInstance().appendTaskLog(id, line); }, id);
            ReportProcessResult(id, result, "Poppler pdfinfo");
        });
    }

    void SplitPdfPages(const std::string& inputPath, const std::string& outputDir) {
        const std::string taskName = "PDF Split Pages: " + Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        std::filesystem::path input, outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto runStamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto base = outputRoot / Core::PathFromUtf8("page_" + Core::PathToUtf8(input.stem()) + "_" + std::to_string(runStamp));
        auto [name, uniquePrefix] = MakeUniqueActiveTarget(taskName, base);
        const std::string in = Core::PathToUtf8(input), prefix = Core::PathToUtf8(uniquePrefix) + "_%d.pdf";
        const std::string exe = PopplerExeOrName(L"pdfseparate.exe");
        TaskManager::getInstance().enqueueTask(name, [in, prefix, exe](int id) {
            const int result = Core::RunProcessCapture({exe, in, prefix},
                [id](const std::string& line) { TaskManager::getInstance().appendTaskLog(id, line); }, id);
            ReportProcessResult(id, result, "Poppler pdfseparate");
        });
    }

    void RenderPdfToPng(const std::string& inputPath, const std::string& outputDir, int dpi) {
        const std::string taskName = "PDF Render PNG: " + Core::PathToUtf8(Core::PathFromUtf8(inputPath).filename());
        if (dpi < 72 || dpi > 600) { EnqueueFailed(taskName, "DPI harus antara 72 dan 600."); return; }
        std::filesystem::path input, outputRoot;
        if (!PreparePaths(inputPath, outputDir, input, outputRoot, taskName)) return;
        const auto runStamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto base = outputRoot / Core::PathFromUtf8("render_" + Core::PathToUtf8(input.stem()) + "_" + std::to_string(runStamp));
        auto [name, prefixPath] = MakeUniqueActiveTarget(taskName, base);
        const std::string in = Core::PathToUtf8(input), prefix = Core::PathToUtf8(prefixPath), exe = PopplerExeOrName(L"pdftoppm.exe");
        TaskManager::getInstance().enqueueTask(name, [in, prefix, exe, dpi](int id) {
            const int result = Core::RunProcessCapture({exe, "-png", "-r", std::to_string(dpi), in, prefix},
                [id](const std::string& line) { TaskManager::getInstance().appendTaskLog(id, line); }, id);
            ReportProcessResult(id, result, "Poppler pdftoppm");
        });
    }

    void MergePdfs(const std::vector<std::string>& inputPaths, const std::string& outputDir) {
        const std::string taskName = "PDF Merge: " + std::to_string(inputPaths.size()) + " files";
        if (inputPaths.size() < 2) { EnqueueFailed(taskName, "Select at least two PDF files to merge."); return; }
        if (outputDir.empty()) { EnqueueFailed(taskName, "The output folder has not been configured."); return; }
        std::vector<std::filesystem::path> inputs;
        for (const auto& raw : inputPaths) {
            std::error_code ec;
            const auto path = Core::PathFromUtf8(raw);
            if (!std::filesystem::is_regular_file(path, ec) || ec) {
                EnqueueFailed(taskName, "File not found: " + raw); return;
            }
            inputs.push_back(path);
        }
        auto outputRoot = Core::PathFromUtf8(outputDir) / L"PDF_Tools";
        std::error_code ec; std::filesystem::create_directories(outputRoot, ec);
        if (ec) { EnqueueFailed(taskName, "Failed to create output folder: " + ec.message()); return; }
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto outputPath = outputRoot / Core::PathFromUtf8("merged_" + std::to_string(stamp) + ".pdf");
        std::vector<std::string> args = {PopplerExeOrName(L"pdfunite.exe")};
        for (const auto& input : inputs) args.push_back(Core::PathToUtf8(input));
        args.push_back(Core::PathToUtf8(outputPath));
        const std::string output = Core::PathToUtf8(outputPath);
        TaskManager::getInstance().enqueueTask(taskName, [args, output](int id) {
            const int result = Core::RunProcessCapture(args,
                [id](const std::string& line) { TaskManager::getInstance().appendTaskLog(id, line); }, id);
            if (result == 0) TaskManager::getInstance().appendTaskLog(id, "Merged PDF saved to: " + output);
            ReportProcessResult(id, result, "Poppler pdfunite");
        });
    }
}
