#include "Modules/Downloader.h"
#include "Core/Platform.h"
#include "Core/ProcessUtils.h"
#include "Core/TaskManager.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace Downloader {
    static std::mutex g_toolMutex;
    static ToolStatus g_toolStatus;
    static std::atomic<bool> g_statusRefreshRunning{false};
    static std::atomic<bool> g_shutdownRequested{false};
    static std::thread g_statusThread;

    std::string NormalizePath(std::string path) {
#if defined(_WIN32)
        std::replace(path.begin(), path.end(), '\\', '/');
#endif
        return path;
    }

    static std::string Trim(const std::string& value) {
        const size_t begin = value.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) return "";
        const size_t end = value.find_last_not_of(" \t\r\n");
        return value.substr(begin, end - begin + 1);
    }

    static bool IsValidUrl(const std::string& url) {
        if (url.empty() || url.find_first_of(" \t\r\n\"") != std::string::npos) return false;
        return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
    }

    static bool IsTikTokUrl(const std::string& url) {
        std::string lower = url;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        const size_t scheme = lower.find("://");
        if (scheme == std::string::npos) return false;
        const size_t hostStart = scheme + 3;
        const size_t hostEnd = lower.find_first_of("/:?#", hostStart);
        const std::string host = lower.substr(hostStart, hostEnd == std::string::npos
            ? std::string::npos : hostEnd - hostStart);
        return host == "tiktok.com" || host.ends_with(".tiktok.com");
    }

    static bool IsDigits(const std::string& value) {
        return !value.empty() && std::all_of(value.begin(), value.end(),
            [](unsigned char ch) { return std::isdigit(ch) != 0; });
    }

    static bool IsAllowedAudioFormat(const std::string& format) {
        return format == "mp3" || format == "m4a" || format == "flac" ||
            format == "wav" || format == "opus" || format == "aac";
    }

    static std::vector<std::string> SplitArgs(const std::string& text) {
        std::vector<std::string> result;
        std::string token;
        char quote = 0;
        bool tokenStarted = false;
        for (size_t i = 0; i < text.size(); ++i) {
            const char ch = text[i];
            if ((ch == '"' || ch == '\'') && (!quote || quote == ch)) {
                if (quote == ch) quote = 0;
                else quote = ch;
                tokenStarted = true;
                continue;
            }
            if (ch == '\\' && quote == '"' && i + 1 < text.size() && text[i + 1] == '"') {
                token.push_back('"');
                ++i;
                tokenStarted = true;
                continue;
            }
            if ((ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') && quote == 0) {
                if (tokenStarted) {
                    result.push_back(token);
                    token.clear();
                    tokenStarted = false;
                }
                continue;
            }
            token.push_back(ch);
            tokenStarted = true;
        }
        if (tokenStarted) result.push_back(token);
        return result;
    }

    static int RunProcessCapture(const std::vector<std::string>& args,
                                 const std::function<void(const std::string&)>& onLine,
                                 int taskId = -1) {
        return Core::RunProcessCapture(args, onLine, taskId, [] {
            return g_shutdownRequested.load();
        });
    }

    static bool ParseProgress(const std::string& line, int& percent) {
        if (line.rfind("[download]", 0) != 0) return false;
        const size_t percentSign = line.find('%');
        if (percentSign == std::string::npos) return false;
        const size_t start = line.rfind(' ', percentSign);
        if (start == std::string::npos) return false;
        try {
            percent = static_cast<int>(std::stod(line.substr(start + 1, percentSign - start - 1)));
        } catch (...) {
            return false;
        }
        return true;
    }

    static void RunYtDlpAndReport(int taskId, std::vector<std::string> args) {
        args.insert(args.begin() + 1, "--newline");
        args.insert(args.begin() + 2, "--no-colors");
        TaskManager& tasks = TaskManager::getInstance();

        const int code = RunProcessCapture(args, [taskId](const std::string& line) {
            TaskManager& instance = TaskManager::getInstance();
            instance.appendTaskLog(taskId, line);
            int percent = 0;
            if (ParseProgress(line, percent)) {
                instance.setTaskProgress(taskId, percent);
                instance.setTaskProgressInfo(taskId, line);
            }
        }, taskId);

        if (code == -1) {
            tasks.appendTaskLog(taskId, "Failed to run " + Core::YtDlpExecutable() +
                ". Make sure the executable is available in the application folder or PATH.");
        }
        if (code == 0) tasks.setTaskProgress(taskId, 100);
        tasks.updateTaskStatus(taskId, code == 0 ? "Completed" : (code == -2 ? "Cancelled" : "Failed"));
    }

    static void EnqueueFailed(const std::string& taskName, const std::string& reason) {
        TaskManager::getInstance().enqueueTask(taskName, [reason](int taskId) {
            TaskManager::getInstance().appendTaskLog(taskId, reason);
            TaskManager::getInstance().updateTaskStatus(taskId, "Failed");
        });
    }

    static std::string VideoFormatSelector(const std::string& quality) {
        if (quality == "4k") return "bestvideo[height<=2160]+bestaudio/best[height<=2160]";
        if (quality == "1080p") return "bestvideo[height<=1080]+bestaudio/best[height<=1080]";
        if (quality == "720p") return "bestvideo[height<=720]+bestaudio/best[height<=720]";
        return "bestvideo+bestaudio/best";
    }

    std::vector<SearchResult> SearchYouTube(const std::string& query, int count) {
        std::vector<SearchResult> results;
        const std::string search = Trim(query);
        if (search.empty() || count < 1 || count > 20) return results;

        const std::vector<std::string> args = {
            Core::YtDlpExecutable(), "--flat-playlist", "--no-warnings",
            "--print", "%(id)s\t%(title)s\t%(channel)s\t%(duration_string)s",
            "ytsearch" + std::to_string(count) + ":" + search
        };

        RunProcessCapture(args, [&results](const std::string& line) {
            std::vector<std::string> fields;
            std::string part;
            std::istringstream stream(line);
            while (std::getline(stream, part, '\t')) fields.push_back(part);
            if (fields.size() < 2) return;

            SearchResult result;
            result.id = fields[0];
            result.title = fields[1];
            result.channel = fields.size() > 2 ? fields[2] : "";
            result.duration = fields.size() > 3 ? fields[3] : "";
            results.push_back(result);
        });

        return results;
    }

    void DownloadYouTubeAdvanced(const YouTubeOptions& input, const std::string& outputDir) {
        YouTubeOptions options = input;
        options.url = Trim(options.url);
        const std::string taskName = "YouTube: " + options.url;

        if (IsTikTokUrl(options.url)) {
            EnqueueFailed(taskName, "The TikTok Downloader is not enabled in this version.");
            return;
        }
        if (!IsValidUrl(options.url)) {
            EnqueueFailed(taskName, "Invalid URL");
            return;
        }
        if (options.isAudioOnly && !IsAllowedAudioFormat(options.audioFormat)) {
            EnqueueFailed(taskName, "Unknown audio format: " + options.audioFormat);
            return;
        }
        if (options.isAudioOnly && !options.audioBitrate.empty() && !IsDigits(options.audioBitrate)) {
            EnqueueFailed(taskName, "Invalid audio bitrate");
            return;
        }

        const std::string safeDir = NormalizePath(outputDir);

        TaskManager::getInstance().enqueueTask(taskName, [options, safeDir](int taskId) {
            std::vector<std::string> args = {Core::YtDlpExecutable()};

            if (options.isAudioOnly) {
                args.push_back("-x");
                args.push_back("--audio-format");
                args.push_back(options.audioFormat);

                const bool lossless = options.audioFormat == "flac" || options.audioFormat == "wav";
                if (!lossless && !options.audioBitrate.empty()) {
                    args.push_back("--audio-quality");
                    args.push_back(options.audioBitrate + "K");
                }
                if (options.embedThumbnail && options.audioFormat != "wav") {
                    args.push_back("--embed-thumbnail");
                }
            } else {
                args.push_back("-f");
                args.push_back(VideoFormatSelector(options.videoQuality));
            }

            args.push_back(options.downloadPlaylist ? "--yes-playlist" : "--no-playlist");

            if (options.embedSubs) {
                args.push_back("--write-subs");
                args.push_back("--embed-subs");
            }

            for (const auto& extra : SplitArgs(options.customArgs)) args.push_back(extra);

            args.push_back("-P");
            args.push_back(safeDir);
            args.push_back(options.url);

            RunYtDlpAndReport(taskId, args);
        });
    }

    void DownloadMusicBySearch(const MusicSearchOptions& input, const std::string& outputDir) {
        MusicSearchOptions options = input;
        options.query = Trim(options.query);
        const std::string taskName = "Music: " + options.query;

        if (options.query.empty() || options.query.find_first_of("\r\n") != std::string::npos) {
            EnqueueFailed(taskName, "Song title is empty or invalid");
            return;
        }
        if (!IsAllowedAudioFormat(options.format)) {
            EnqueueFailed(taskName, "Unknown audio format: " + options.format);
            return;
        }

        const std::string safeDir = NormalizePath(outputDir);

        TaskManager::getInstance().enqueueTask(taskName, [options, safeDir](int taskId) {
            std::vector<std::string> args = {Core::YtDlpExecutable()};
            args.push_back("-f");
            args.push_back("bestaudio/best");
            args.push_back("-x");
            args.push_back("--audio-format");
            args.push_back(options.format);

            if (options.format == "mp3" || options.format == "m4a" || options.format == "aac") {
                args.push_back("--audio-quality");
                args.push_back("0");
            }

            args.push_back("--embed-metadata");
            if (options.format == "mp3" || options.format == "m4a" || options.format == "flac") {
                args.push_back("--embed-thumbnail");
            }

            args.push_back("--no-playlist");
            args.push_back("-P");
            args.push_back(safeDir);
            args.push_back("ytsearch1:" + options.query);

            RunYtDlpAndReport(taskId, args);
        });
    }

    void DownloadTikTok(const TikTokOptions& input, const std::string&) {
        const std::string url = Trim(input.url);
        EnqueueFailed("TikTok: " + url,
            "The TikTok Downloader is not available in this version; the feature is intentionally disabled.");
    }

#if defined(_WIN32)
    static void RunPowerShellTask(int taskId, const std::string& script) {
        const int code = RunProcessCapture({"powershell", "-NoProfile", "-Command", script},
            [taskId](const std::string& line) {
                TaskManager::getInstance().appendTaskLog(taskId, line);
            }, taskId);
        TaskManager::getInstance().updateTaskStatus(
            taskId, code == 0 ? "Completed" : (code == -2 ? "Cancelled" : "Failed"));
    }
#else
    static void RunShellTask(int taskId, const std::string& script) {
        const int code = RunProcessCapture({"/bin/sh", "-c", script},
            [taskId](const std::string& line) {
                TaskManager::getInstance().appendTaskLog(taskId, line);
            }, taskId);
        TaskManager::getInstance().updateTaskStatus(
            taskId, code == 0 ? "Completed" : (code == -2 ? "Cancelled" : "Failed"));
    }
#endif

    void DownloadBinaries() {
        TaskManager::getInstance().enqueueTask("Download " + Core::YtDlpExecutable(), [](int taskId) {
#if defined(_WIN32)
            RunPowerShellTask(taskId, R"PS(
$ErrorActionPreference='Stop'
$tmp='yt-dlp.exe.download'
Invoke-WebRequest -Uri 'https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe' -OutFile $tmp
if ((Get-Item $tmp).Length -lt 100000) { throw 'Downloaded yt-dlp binary is unexpectedly small' }
Move-Item -LiteralPath $tmp -Destination 'yt-dlp.exe' -Force
)PS");
#else
            RunShellTask(taskId, R"SH(
set -e
tmp=yt-dlp.download
case "$(uname -m)" in
    x86_64|amd64) asset=yt-dlp_linux ;;
    aarch64|arm64) asset=yt-dlp_linux_aarch64 ;;
    armv7l|armv6l) asset=yt-dlp_linux_armv7l ;;
    *) asset=yt-dlp ;;
esac
url="https://github.com/yt-dlp/yt-dlp/releases/latest/download/$asset"
if command -v curl >/dev/null 2>&1; then
    curl -fL --retry 3 -o "$tmp" "$url"
elif command -v wget >/dev/null 2>&1; then
    wget -O "$tmp" "$url"
else
    echo "curl or wget is required to download yt-dlp" >&2
    exit 1
fi
size=$(wc -c < "$tmp")
if [ "$size" -lt 100000 ]; then
    echo "Downloaded yt-dlp binary is unexpectedly small" >&2
    exit 1
fi
chmod +x "$tmp"
mv -f "$tmp" yt-dlp
)SH");
#endif
        });
    }

    void DownloadFFmpeg() {
        TaskManager::getInstance().enqueueTask("Download FFmpeg", [](int taskId) {
#if defined(_WIN32)
            RunPowerShellTask(taskId, R"PS(
$ErrorActionPreference='Stop'
$url='https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip'
$zip='ffmpeg.download.zip'
$dir='ffmpeg_download_temp'
Invoke-WebRequest -Uri $url -OutFile $zip
Expand-Archive -LiteralPath $zip -DestinationPath $dir -Force
$binPath=(Get-ChildItem -LiteralPath $dir -Recurse -Filter 'ffmpeg.exe' | Select-Object -First 1).DirectoryName
if (-not $binPath -or -not (Test-Path (Join-Path $binPath 'ffprobe.exe'))) { throw 'FFmpeg binaries were not found in the archive' }
Copy-Item (Join-Path $binPath 'ffmpeg.exe') 'ffmpeg.exe.download' -Force
Copy-Item (Join-Path $binPath 'ffprobe.exe') 'ffprobe.exe.download' -Force
Move-Item 'ffmpeg.exe.download' 'ffmpeg.exe' -Force
Move-Item 'ffprobe.exe.download' 'ffprobe.exe' -Force
Remove-Item $zip -Force
Remove-Item $dir -Recurse -Force
)PS");
#else
            RunShellTask(taskId, R"SH(
set -e
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
url=https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-linux64-gpl.tar.xz
archive="$work/ffmpeg.tar.xz"
if command -v curl >/dev/null 2>&1; then
    curl -fL --retry 3 -o "$archive" "$url"
elif command -v wget >/dev/null 2>&1; then
    wget -O "$archive" "$url"
else
    echo "curl or wget is required to download FFmpeg" >&2
    exit 1
fi
tar -xJf "$archive" -C "$work"
ffmpeg_path=$(find "$work" -type f -name ffmpeg | head -n 1)
if [ -z "$ffmpeg_path" ]; then
    echo "FFmpeg was not found in the archive" >&2
    exit 1
fi
bin_dir=$(dirname "$ffmpeg_path")
if [ ! -f "$bin_dir/ffprobe" ]; then
    echo "ffprobe was not found in the archive" >&2
    exit 1
fi
cp "$bin_dir/ffmpeg" ffmpeg.download
cp "$bin_dir/ffprobe" ffprobe.download
chmod +x ffmpeg.download ffprobe.download
mv -f ffmpeg.download ffmpeg
mv -f ffprobe.download ffprobe
)SH");
#endif
        });
    }

    void RefreshToolStatusAsync(bool checkLatest) {
        if (g_shutdownRequested.load()) return;
        bool expected = false;
        if (!g_statusRefreshRunning.compare_exchange_strong(expected, true)) return;
        if (g_statusThread.joinable()) g_statusThread.join();
        g_statusThread = std::thread([checkLatest]() {
            ToolStatus status;
            status.checked = true;

            std::vector<std::string> output;
            auto collect = [&output](const std::string& line) { output.push_back(line); };

            if (RunProcessCapture({Core::YtDlpExecutable(), "--version"}, collect) == 0 && !output.empty()) {
                status.ytDlpVersion = Trim(output[0]);
            }

            output.clear();
            if (RunProcessCapture({Core::FFmpegExecutable(), "-version"}, collect) == 0 && !output.empty()) {
                status.ffmpegVersion = output[0].substr(0, 60);
            }

            output.clear();
            if (checkLatest) {
#if defined(_WIN32)
                RunProcessCapture({"powershell", "-NoProfile", "-Command",
                    "(Invoke-RestMethod -Uri 'https://api.github.com/repos/yt-dlp/yt-dlp/releases/latest' -TimeoutSec 10).tag_name"},
                    collect);
#else
                RunProcessCapture({"/bin/sh", "-c",
                    R"SH(curl -fsSL https://api.github.com/repos/yt-dlp/yt-dlp/releases/latest | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n 1)SH"},
                    collect);
#endif
                if (!output.empty()) status.ytDlpLatest = Trim(output[0]);
            }

            {
                std::lock_guard<std::mutex> lock(g_toolMutex);
                g_toolStatus = status;
            }
            g_statusRefreshRunning.store(false);
        });
    }

    void RequestShutdown() {
        g_shutdownRequested.store(true);
    }

    void WaitForToolStatusRefresh() {
        if (g_statusThread.joinable()) g_statusThread.join();
    }

    ToolStatus GetToolStatus() {
        std::lock_guard<std::mutex> lock(g_toolMutex);
        return g_toolStatus;
    }
}
