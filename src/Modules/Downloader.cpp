#include "Modules/Downloader.h"
#include "Core/TaskManager.h"
#include "Core/ProcessUtils.h"
#include "Core/Settings.h"
#include <atomic>
#include <algorithm>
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
    static std::atomic<bool> g_statusRefreshRunning{ false };
    static std::atomic<bool> g_shutdownRequested{ false };
    static std::thread g_statusThread;

    std::string NormalizePath(std::string path) {
        std::replace(path.begin(), path.end(), '\\', '/');
        return path;
    }

    static std::string Trim(const std::string& s) {
        size_t b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) return "";
        size_t e = s.find_last_not_of(" \t\r\n");
        return s.substr(b, e - b + 1);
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

    static bool IsDigits(const std::string& s) {
        return !s.empty() && std::all_of(s.begin(), s.end(),
            [](unsigned char c) { return std::isdigit(c) != 0; });
    }

    static bool IsAllowedAudioFormat(const std::string& f) {
        return f == "mp3" || f == "m4a" || f == "flac" || f == "wav" || f == "opus" || f == "aac";
    }

    // Split advanced flags while preserving whitespace inside quoted values.
    // No shell is involved: every resulting token is passed as a distinct process argument.
    static std::vector<std::string> SplitArgs(const std::string& s) {
        std::vector<std::string> out;
        std::string token;
        char quote = 0;
        bool tokenStarted = false;
        for (size_t i = 0; i < s.size(); ++i) {
            const char ch = s[i];
            if ((ch == '"' || ch == '\'') && (!quote || quote == ch)) {
                if (quote == ch) quote = 0;
                else quote = ch;
                tokenStarted = true;
                continue;
            }
            if (ch == '\\' && quote == '"' && i + 1 < s.size() && s[i + 1] == '"') {
                token.push_back('"');
                ++i;
                tokenStarted = true;
                continue;
            }
            if ((ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') && quote == 0) {
                if (tokenStarted) {
                    out.push_back(token);
                    token.clear();
                    tokenStarted = false;
                }
                continue;
            }
            token.push_back(ch);
            tokenStarted = true;
        }
        if (tokenStarted) out.push_back(token);
        return out;
    }

    static int RunProcessCapture(const std::vector<std::string>& args,
                                 const std::function<void(const std::string&)>& onLine,
                                 int taskId = -1) {
        return Core::RunProcessCapture(args, onLine, taskId, [] {
            return g_shutdownRequested.load();
        });
    }

    // Membaca persen dari baris progres yt-dlp, misalnya "[download]  45.3% of 3.45MiB"
    static bool ParseProgress(const std::string& line, int& percent) {
        if (line.rfind("[download]", 0) != 0) return false;
        size_t pct = line.find('%');
        if (pct == std::string::npos) return false;
        size_t start = line.rfind(' ', pct);
        if (start == std::string::npos) return false;
        try {
            percent = static_cast<int>(std::stod(line.substr(start + 1, pct - start - 1)));
        } catch (...) {
            return false;
        }
        return true;
    }

    // Menjalankan yt-dlp, menyimpan output sebagai log task, dan memperbarui progres serta status
    static void RunYtDlpAndReport(int taskId, std::vector<std::string> args) {
        args.insert(args.begin() + 1, std::string("--newline"));
        args.insert(args.begin() + 2, std::string("--no-colors"));
        TaskManager& tm = TaskManager::getInstance();

        int code = RunProcessCapture(args, [taskId](const std::string& line) {
            TaskManager& t = TaskManager::getInstance();
            t.appendTaskLog(taskId, line);
            int pct = 0;
            if (ParseProgress(line, pct)) {
                t.setTaskProgress(taskId, pct);
                t.setTaskProgressInfo(taskId, line);
            }
        }, taskId);

        if (code == -1) {
            tm.appendTaskLog(taskId, "Failed to run yt-dlp.exe. Make sure the file exists in the application folder.");
        }
        if (code == 0) tm.setTaskProgress(taskId, 100);
        tm.updateTaskStatus(taskId, code == 0 ? "Completed" : (code == -2 ? "Cancelled" : "Failed"));
    }

    static void EnqueueFailed(const std::string& taskName, const std::string& reason) {
        TaskManager::getInstance().enqueueTask(taskName, [reason](int taskId) {
            TaskManager::getInstance().appendTaskLog(taskId, reason);
            TaskManager::getInstance().updateTaskStatus(taskId, "Failed");
        });
    }

    static std::string VideoFormatSelector(const std::string& quality) {
        if (quality == "4k")    return "bestvideo[height<=2160]+bestaudio/best[height<=2160]";
        if (quality == "1080p") return "bestvideo[height<=1080]+bestaudio/best[height<=1080]";
        if (quality == "720p")  return "bestvideo[height<=720]+bestaudio/best[height<=720]";
        return "bestvideo+bestaudio/best";
    }

    std::vector<SearchResult> SearchYouTube(const std::string& query, int count) {
        std::vector<SearchResult> results;
        std::string q = Trim(query);
        if (q.empty() || count < 1 || count > 20) return results;

        std::vector<std::string> args = {
            "yt-dlp.exe", "--flat-playlist", "--no-warnings",
            "--print", "%(id)s\t%(title)s\t%(channel)s\t%(duration_string)s",
            "ytsearch" + std::to_string(count) + ":" + q
        };

        RunProcessCapture(args, [&results](const std::string& line) {
            std::vector<std::string> f;
            std::string part;
            std::istringstream iss(line);
            while (std::getline(iss, part, '\t')) f.push_back(part);
            if (f.size() < 2) return;

            SearchResult r;
            r.id = f[0];
            r.title = f[1];
            r.channel = f.size() > 2 ? f[2] : "";
            r.duration = f.size() > 3 ? f[3] : "";
            results.push_back(r);
        });

        return results;
    }

    void DownloadYouTubeAdvanced(const YouTubeOptions& in, const std::string& outputDir) {
        YouTubeOptions opts = in;
        opts.url = Trim(opts.url);
        std::string taskName = "YouTube: " + opts.url;

        if (IsTikTokUrl(opts.url)) {
            EnqueueFailed(taskName, "The TikTok Downloader is not enabled in this version.");
            return;
        }
        if (!IsValidUrl(opts.url)) {
            EnqueueFailed(taskName, "Invalid URL");
            return;
        }
        if (opts.isAudioOnly && !IsAllowedAudioFormat(opts.audioFormat)) {
            EnqueueFailed(taskName, "Unknown audio format: " + opts.audioFormat);
            return;
        }
        if (opts.isAudioOnly && !opts.audioBitrate.empty() && !IsDigits(opts.audioBitrate)) {
            EnqueueFailed(taskName, "Invalid audio bitrate");
            return;
        }

        std::string safeDir = NormalizePath(outputDir);

        TaskManager::getInstance().enqueueTask(taskName, [opts, safeDir](int taskId) {
            std::vector<std::string> args = { "yt-dlp.exe" };

            if (opts.isAudioOnly) {
                args.push_back("-x");
                args.push_back("--audio-format");
                args.push_back(opts.audioFormat);

                bool lossless = (opts.audioFormat == "flac" || opts.audioFormat == "wav");
                if (!lossless && !opts.audioBitrate.empty()) {
                    args.push_back("--audio-quality");
                    args.push_back(opts.audioBitrate + "K");
                }
                if (opts.embedThumbnail && opts.audioFormat != "wav") {
                    args.push_back("--embed-thumbnail");
                }
            } else {
                args.push_back("-f");
                args.push_back(VideoFormatSelector(opts.videoQuality));
            }

            args.push_back(opts.downloadPlaylist ? "--yes-playlist" : "--no-playlist");

            if (opts.embedSubs) {
                args.push_back("--write-subs");
                args.push_back("--embed-subs");
            }

            for (const auto& a : SplitArgs(opts.customArgs)) {
                args.push_back(a);
            }

            args.push_back("-P");
            args.push_back(safeDir);
            args.push_back(opts.url);

            RunYtDlpAndReport(taskId, args);
        });
    }

    void DownloadMusicBySearch(const MusicSearchOptions& in, const std::string& outputDir) {
        MusicSearchOptions opts = in;
        opts.query = Trim(opts.query);
        std::string taskName = "Music: " + opts.query;

        if (opts.query.empty() || opts.query.find_first_of("\r\n") != std::string::npos) {
            EnqueueFailed(taskName, "Song title is empty or invalid");
            return;
        }
        if (!IsAllowedAudioFormat(opts.format)) {
            EnqueueFailed(taskName, "Unknown audio format: " + opts.format);
            return;
        }

        std::string safeDir = NormalizePath(outputDir);

        TaskManager::getInstance().enqueueTask(taskName, [opts, safeDir](int taskId) {
            std::vector<std::string> args = { "yt-dlp.exe" };
            args.push_back("-f");
            args.push_back("bestaudio/best");
            args.push_back("-x");
            args.push_back("--audio-format");
            args.push_back(opts.format);

            if (opts.format == "mp3" || opts.format == "m4a" || opts.format == "aac") {
                args.push_back("--audio-quality");
                args.push_back("0");
            }

            args.push_back("--embed-metadata");
            if (opts.format == "mp3" || opts.format == "m4a" || opts.format == "flac") {
                args.push_back("--embed-thumbnail");
            }

            args.push_back("--no-playlist");
            args.push_back("-P");
            args.push_back(safeDir);
            args.push_back("ytsearch1:" + opts.query);

            RunYtDlpAndReport(taskId, args);
        });
    }

    void DownloadTikTok(const TikTokOptions& in, const std::string&) {
        // Deliberately disabled until the project has separate, well-tested handling
        // for the desktop/mobile URL families. The UI is also disabled in this build.
        const std::string url = Trim(in.url);
        EnqueueFailed("TikTok: " + url,
            "The TikTok Downloader is not available in this version; the feature is intentionally disabled.");
    }

    // Menjalankan skrip PowerShell dan mencatat outputnya ke log task
    static void RunPowerShellTask(int taskId, const std::string& script) {
        int code = RunProcessCapture({ "powershell", "-NoProfile", "-Command", script },
            [taskId](const std::string& line) {
                TaskManager::getInstance().appendTaskLog(taskId, line);
            }, taskId);
        TaskManager::getInstance().updateTaskStatus(taskId, code == 0 ? "Completed" : (code == -2 ? "Cancelled" : "Failed"));
    }

    void DownloadBinaries() {
        TaskManager::getInstance().enqueueTask("Download yt-dlp.exe", [](int taskId) {
            RunPowerShellTask(taskId,
                "$ErrorActionPreference='Stop'; $tmp='yt-dlp.exe.download'; "
                "Invoke-WebRequest -Uri 'https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe' -OutFile $tmp; "
                "if ((Get-Item $tmp).Length -lt 100000) { throw 'Downloaded yt-dlp binary is unexpectedly small'; } "
                "Move-Item -LiteralPath $tmp -Destination 'yt-dlp.exe' -Force");
        });
    }

    void DownloadFFmpeg() {
        TaskManager::getInstance().enqueueTask("Download FFmpeg", [](int taskId) {
            RunPowerShellTask(taskId,
                "$ErrorActionPreference='Stop'; "
                "$url='https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip'; "
                "$zip='ffmpeg.download.zip'; $dir='ffmpeg_download_temp'; "
                "Invoke-WebRequest -Uri $url -OutFile $zip; "
                "Expand-Archive -LiteralPath $zip -DestinationPath $dir -Force; "
                "$binPath=(Get-ChildItem -LiteralPath $dir -Recurse -Filter 'ffmpeg.exe' | Select-Object -First 1).DirectoryName; "
                "if (-not $binPath -or -not (Test-Path (Join-Path $binPath 'ffprobe.exe'))) { throw 'FFmpeg binaries were not found in the archive'; } "
                "Copy-Item (Join-Path $binPath 'ffmpeg.exe') 'ffmpeg.exe.download' -Force; "
                "Copy-Item (Join-Path $binPath 'ffprobe.exe') 'ffprobe.exe.download' -Force; "
                "Move-Item 'ffmpeg.exe.download' 'ffmpeg.exe' -Force; "
                "Move-Item 'ffprobe.exe.download' 'ffprobe.exe' -Force; "
                "Remove-Item $zip -Force; Remove-Item $dir -Recurse -Force");
        });
    }

    // Cek versi yt-dlp dan FFmpeg yang terpasang, plus versi yt-dlp terbaru dari GitHub.
    // Berjalan di background supaya UI tidak macet.
    void RefreshToolStatusAsync(bool checkLatest) {
        if (g_shutdownRequested.load()) return;
        bool expected = false;
        if (!g_statusRefreshRunning.compare_exchange_strong(expected, true)) return;
        if (g_statusThread.joinable()) g_statusThread.join();
        g_statusThread = std::thread([checkLatest]() {
            ToolStatus st;
            st.checked = true;

            std::vector<std::string> out;
            auto collect = [&out](const std::string& l) { out.push_back(l); };

            if (RunProcessCapture({ "yt-dlp.exe", "--version" }, collect) == 0 && !out.empty()) {
                st.ytDlpVersion = Trim(out[0]);
            }

            out.clear();
            if (RunProcessCapture({ "ffmpeg.exe", "-version" }, collect) == 0 && !out.empty()) {
                st.ffmpegVersion = out[0].substr(0, 60);
            }

            out.clear();
            if (checkLatest && RunProcessCapture({ "powershell", "-NoProfile", "-Command",
                    "(Invoke-RestMethod -Uri 'https://api.github.com/repos/yt-dlp/yt-dlp/releases/latest' -TimeoutSec 10).tag_name" },
                    collect) == 0 && !out.empty()) {
                st.ytDlpLatest = Trim(out[0]);
            }

            {
                std::lock_guard<std::mutex> lock(g_toolMutex);
                g_toolStatus = st;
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
