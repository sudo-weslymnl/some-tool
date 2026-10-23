#pragma once
#include <string>
#include <vector>

namespace Downloader {
    struct YouTubeOptions {
        std::string url;
        bool isAudioOnly = true;
        std::string audioFormat = "mp3";
        std::string audioBitrate = "320";
        std::string videoQuality = "best";
        bool downloadPlaylist = false;
        bool embedSubs = false;
        bool embedThumbnail = false;
        std::string customArgs = "";
    };

    struct TikTokOptions {
        std::string url;
        bool audioOnly = false;
        std::string format = "mp4";   // "mp4" untuk video, atau mp3 / m4a / flac / wav
    };

    struct MusicSearchOptions {
        std::string query;
        std::string format = "mp3";
    };

    struct SearchResult {
        std::string id;
        std::string title;
        std::string channel;
        std::string duration;
    };

    struct ToolStatus {
        bool checked = false;
        std::string ytDlpVersion;
        std::string ytDlpLatest;
        std::string ffmpegVersion;
    };

    std::vector<SearchResult> SearchYouTube(const std::string& query, int count);
    void DownloadYouTubeAdvanced(const YouTubeOptions& opts, const std::string& outputDir);
    void DownloadMusicBySearch(const MusicSearchOptions& opts, const std::string& outputDir);
    void DownloadTikTok(const TikTokOptions& opts, const std::string& outputDir);
    void DownloadBinaries();
    void DownloadFFmpeg();

    void RefreshToolStatusAsync(bool checkLatest = true);
    void RequestShutdown();
    void WaitForToolStatusRefresh();
    ToolStatus GetToolStatus();
}
