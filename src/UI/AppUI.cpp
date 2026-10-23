#include "UI/AppUI.h"
#include "UI/Theme.h"
#include "Core/PathUtils.h"
#include "Modules/Downloader.h"
#include "Modules/MediaConverter.h"
#include "Modules/PdfConverter.h"
#include "Core/Settings.h"
#include "Core/Localization.h"
#include "Core/TaskManager.h"
#include "Core/TrayIcon.h"
#include <imgui.h>
#include <string>
#include <cstdio>
#include <cwchar>
#include <chrono>
#include <future>
#include <algorithm>
#include <cctype>
#include <unordered_set>
#include <vector>
#include <mutex>
#include <set>
#include <sstream>
#include <filesystem>
#include <system_error>
#include <thread>
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <shlobj.h>
#include <objbase.h>

bool Localization::ImGuiComboBridge(const char* label, int* currentItem, const char* const items[], int itemCount,
                                      int popupMaxHeightInItems) {
    return ImGui::Combo(Localization::L(label), currentItem, items, itemCount, popupMaxHeightInItems);
}

namespace AppUI {

    static std::string g_uiMessage;

    std::string OpenWinFileDialog() {
        OPENFILENAMEW ofn{};
        wchar_t szFile[2048] = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = nullptr;
        ofn.lpstrFile = szFile;
        ofn.nMaxFile = static_cast<DWORD>(IM_ARRAYSIZE(szFile));
        ofn.lpstrFilter = (Settings::getInstance().language == "id-ID")
            ? L"Semua File\0*.*\0File Media\0*.mp4;*.mkv;*.avi;*.mov;*.mp3;*.wav;*.flac;*.aac\0File PDF\0*.pdf\0"
            : L"All Files\0*.*\0Media Files\0*.mp4;*.mkv;*.avi;*.mov;*.mp3;*.wav;*.flac;*.aac\0PDF Files\0*.pdf\0";
        ofn.nFilterIndex = 1;
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

        if (GetOpenFileNameW(&ofn) != TRUE) return {};
        return Core::PathToUtf8(std::filesystem::path(szFile));
    }

    static std::string BrowseForFolder() {
        const HRESULT coResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const bool shouldUninitialize = (coResult == S_OK || coResult == S_FALSE);

        BROWSEINFOW browse{};
        browse.lpszTitle = (Settings::getInstance().language == "id-ID") ? L"Pilih folder download" : L"Choose download folder";
        browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&browse);
        std::string result;
        if (item) {
            wchar_t folder[MAX_PATH] = {};
            if (SHGetPathFromIDListW(item, folder)) {
                result = Core::PathToUtf8(std::filesystem::path(folder));
            }
            CoTaskMemFree(item);
        }

        if (shouldUninitialize) CoUninitialize();
        return result;
    }

    static bool OpenOutputFolder() {
        std::error_code ec;
        const std::string configuredDir = Settings::getInstance().outputDirectory.empty()
            ? std::string("downloads") : Settings::getInstance().outputDirectory;
        const std::filesystem::path dir = Core::PathFromUtf8(configuredDir);

        std::filesystem::create_directories(dir, ec);
        if (ec) {
            g_uiMessage = "Failed to create the download folder: " + ec.message();
            return false;
        }

        const std::filesystem::path absDir = std::filesystem::absolute(dir, ec);
        if (ec) {
            g_uiMessage = "Failed to determine the folder location: " + ec.message();
            return false;
        }

        const auto result = reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", absDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) {
            g_uiMessage = "Windows could not open the download folder.";
            return false;
        }
        g_uiMessage.clear();
        return true;
    }

    void RenderMainWindow() {
        ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize, ImGuiCond_Always);

        ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        ImGui::Begin(Localization::L("All In One Tool by A3V"), nullptr, window_flags);
        if (!g_uiMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.30f, 1.0f), "%s", Localization::Text(g_uiMessage).c_str());
        }

        if (ImGui::BeginTabBar("MainTabs")) {
            if (ImGui::BeginTabItem(Localization::L("Dashboard"))) {
                RenderDashboardTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("YouTube Advanced"))) {
                RenderYouTubeTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("Music Search"))) {
                RenderMusicSearchTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("Batch Download"))) {
                RenderBatchTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("TikTok Downloader"))) {
                RenderTikTokTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("FFmpeg Media Converter"))) {
                RenderMediaConverterTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("PDF Tools"))) {
                RenderPdfConverterTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("Queue & History"))) {
                RenderQueueTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Localization::L("Settings"))) {
                RenderSettingsTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::End();
    }

    void RenderDashboardTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("All In One Tool by A3V"));
        ImGui::TextDisabled(Localization::L("One place for downloads, media conversion, and PDF utilities."));
        ImGui::Separator();
        ImGui::Spacing();

        const auto tasks = TaskManager::getInstance().getTasks();
        int queued = 0, running = 0, completed = 0, failed = 0, cancelled = 0;
        for (const auto& task : tasks) {
            if (task.status == "Queued") ++queued;
            else if (task.status == "Running" || task.status == "Cancelling") ++running;
            else if (task.status == "Completed") ++completed;
            else if (task.status == "Failed") ++failed;
            else if (task.status == "Cancelled") ++cancelled;
        }

        if (ImGui::BeginTable("DashboardStats", 3, ImGuiTableFlags_SizingStretchSame)) {
            auto stat = [](const char* id, const char* label, int value, const ImVec4& color) {
                ImGui::TableNextColumn();
                ImGui::BeginChild(id, ImVec2(0, 74), true);
                ImGui::TextDisabled("%s", Localization::L(label));
                ImGui::TextColored(color, "%d", value);
                ImGui::EndChild();
            };
            stat("DashQueued", "Queued", queued, ImVec4(0.75f, 0.78f, 0.86f, 1.0f));
            stat("DashRunning", "Running", running, ImVec4(1.0f, 0.76f, 0.28f, 1.0f));
            stat("DashCompleted", "Completed", completed, ImVec4(0.28f, 0.82f, 0.42f, 1.0f));
            stat("DashFailed", "Failed", failed, ImVec4(0.95f, 0.32f, 0.32f, 1.0f));
            stat("DashCancelled", "Cancelled", cancelled, ImVec4(0.68f, 0.70f, 0.76f, 1.0f));
            stat("DashTotal", "Total tasks", static_cast<int>(tasks.size()), ImVec4(0.35f, 0.65f, 1.0f, 1.0f));
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Text(Localization::L("Quick actions"));
        if (ImGui::Button(Localization::L("Open download folder"), ImVec2(190, 34))) OpenOutputFolder();
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Check tool status"), ImVec2(160, 34)))
            Downloader::RefreshToolStatusAsync(true);

        ImGui::Spacing();
        ImGui::Separator();
        const auto tools = Downloader::GetToolStatus();
        ImGui::Text(Localization::L("Dependency status"));
        ImGui::BulletText(Localization::L("yt-dlp: %s"), tools.ytDlpVersion.empty() ? Localization::L("not found") : tools.ytDlpVersion.c_str());
        ImGui::BulletText(Localization::L("FFmpeg: %s"), tools.ffmpegVersion.empty() ? Localization::L("not found") : tools.ffmpegVersion.c_str());
        ImGui::BulletText(Localization::L("Ghostscript: %s"), PdfConverter::IsGhostscriptAvailable() ? Localization::L("detected") : Localization::L("not detected"));
        ImGui::BulletText(Localization::L("Poppler pdfimages: %s"), PdfConverter::IsPopplerToolAvailable("pdfimages.exe") ? Localization::L("detected") : Localization::L("not detected"));
        ImGui::Spacing();
        ImGui::TextWrapped(Localization::L("Tips: if a task fails, open Queue & History, select Log to review the cause, then use Retry after fixing the issue."));
        ImGui::TextDisabled(Localization::L("The TikTok Downloader is under development and is intentionally disabled for now."));
    }

    void RenderYouTubeTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("YouTube Advanced Suite (yt-dlp Engine)"));
        ImGui::Separator();
        ImGui::Spacing();

        // Semua pilihan disimpan di sini (di luar if), supaya bisa dibaca saat tombol ditekan
        static char urlBuffer[1024] = "";
        static bool isAudioOnly = true;

        static int audioFormatIdx = 0;
        static const char* audioFormats[]   = { "mp3", "m4a", "flac", "wav" };

        static int bitrateIdx = 0;
        static const char* bitrateLabels[]  = { "320 kbps (Best)", "256 kbps (High)", "192 kbps (Standard)", "128 kbps (Low)" };
        static const char* bitrateValues[]  = { "320", "256", "192", "128" };

        static bool embedThumb = true;

        static int qualityIdx = 0;
        static const char* qualityLabels[]  = { "Best Available", "4K (2160p)", "1080p (FHD)", "720p (HD)" };
        static const char* qualityValues[]  = { "best", "4k", "1080p", "720p" };

        static bool downloadPlaylist = false;
        static bool embedSubs = false;
        static char customArgsBuffer[256] = "";

        ImGui::InputText(Localization::L("Video / Playlist URL"), urlBuffer, sizeof(urlBuffer));
        ImGui::Spacing();

        ImGui::Checkbox(Localization::L("Download Audio Only (Extract)"), &isAudioOnly);

        if (isAudioOnly) {
            Localization::Combo("Audio Format", &audioFormatIdx, audioFormats, IM_ARRAYSIZE(audioFormats));
            Localization::Combo("Audio Bitrate", &bitrateIdx, bitrateLabels, IM_ARRAYSIZE(bitrateLabels));
            ImGui::Checkbox(Localization::L("Embed Thumbnail into Audio"), &embedThumb);
            ImGui::TextDisabled(Localization::L("Bitrate only affects MP3, M4A, and AAC. FLAC and WAV are always lossless."));
        } else {
            Localization::Combo("Video Quality / Resolution", &qualityIdx, qualityLabels, IM_ARRAYSIZE(qualityLabels));
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Checkbox(Localization::L("Allow Playlist Download"), &downloadPlaylist);
        ImGui::Checkbox(Localization::L("Download & Embed Subtitles"), &embedSubs);
        ImGui::InputText(Localization::L("Custom yt-dlp Flags (Advanced)"), customArgsBuffer, sizeof(customArgsBuffer));
        ImGui::TextDisabled(Localization::L("Separate flags with spaces; use quotation marks for values containing spaces."));

        ImGui::Spacing();
        if (ImGui::Button(Localization::L("Start YouTube Download"), ImVec2(220, 35))) {
            Downloader::YouTubeOptions opts;
            opts.url = std::string(urlBuffer);
            opts.isAudioOnly = isAudioOnly;
            opts.downloadPlaylist = downloadPlaylist;
            opts.embedSubs = embedSubs;
            opts.customArgs = std::string(customArgsBuffer);

            if (isAudioOnly) {
                opts.audioFormat = audioFormats[audioFormatIdx];
                opts.audioBitrate = bitrateValues[bitrateIdx];
                opts.embedThumbnail = embedThumb;
            } else {
                opts.videoQuality = qualityValues[qualityIdx];
            }

            std::string outputDir = Settings::getInstance().outputDirectory;
            Downloader::DownloadYouTubeAdvanced(opts, outputDir);
        }
    }

    void RenderMusicSearchTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("Music Search Downloader (yt-dlp Engine)"));
        ImGui::Separator();
        ImGui::Spacing();

        static char queryBuffer[256] = "";
        static int formatIdx = 0;
        static const char* formatLabels[] = { "MP3", "M4A", "FLAC", "Opus (convert if needed)", "WAV" };
        static const char* formatValues[] = { "mp3", "m4a", "flac", "opus", "wav" };
        static std::vector<Downloader::SearchResult> results;
        static bool searching = false;
        static std::string statusText;
        static std::future<std::vector<Downloader::SearchResult>> searchFuture;

        // Future owns the worker lifetime; closing the app will not leave a detached thread
        // accessing UI state after static objects are destroyed.
        if (searching && searchFuture.valid() &&
            searchFuture.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            try {
                results = searchFuture.get();
                statusText = results.empty()
                    ? "No results. Check the song name, yt-dlp, or your internet connection."
                    : std::string();
            } catch (const std::exception& ex) {
                results.clear();
                statusText = std::string("Search failed: ") + ex.what();
            } catch (...) {
                results.clear();
                statusText = "Search failed because of an unknown error.";
            }
            searching = false;
        }

        ImGui::InputText(Localization::L("Artist - Song Title"), queryBuffer, sizeof(queryBuffer));
        Localization::Combo("Format", &formatIdx, formatLabels, IM_ARRAYSIZE(formatLabels));
        ImGui::Spacing();

        ImGui::BeginDisabled(searching);
        if (ImGui::Button(Localization::L("Search"), ImVec2(120, 30))) {
            const std::string query(queryBuffer);
            if (query.find_first_not_of(" \t\r\n") == std::string::npos) {
                statusText = "Enter an artist or song title first.";
            } else {
                try {
                    results.clear();
                    searching = true;
                    statusText = "Searching YouTube...";
                    searchFuture = std::async(std::launch::async, [query] {
                        return Downloader::SearchYouTube(query, 5);
                    });
                } catch (const std::exception& ex) {
                    searching = false;
                    statusText = std::string("Unable to start search: ") + ex.what();
                }
            }
        }
        ImGui::EndDisabled();

        if (!statusText.empty()) {
            ImGui::SameLine();
            ImGui::TextWrapped("%s", Localization::Text(statusText).c_str());
        }
        ImGui::Spacing();

        if (!results.empty()) {
            const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
            const float searchTableHeight = std::max(140.0f, ImGui::GetContentRegionAvail().y - 8.0f);
            if (ImGui::BeginTable("SearchTable", 4, flags, ImVec2(0, searchTableHeight))) {
                ImGui::TableSetupColumn(Localization::L("Title"), ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn(Localization::L("Channel"), ImGuiTableColumnFlags_WidthFixed, 180.0f);
                ImGui::TableSetupColumn(Localization::L("Duration"), ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableSetupColumn(Localization::L("Action"), ImGuiTableColumnFlags_WidthFixed, 110.0f);
                ImGui::TableHeadersRow();

                for (size_t i = 0; i < results.size(); ++i) {
                    const auto& result = results[i];
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(result.title.c_str());
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(result.channel.c_str());
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextUnformatted(result.duration.c_str());
                    ImGui::TableSetColumnIndex(3);

                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::Button(Localization::L("Download"), ImVec2(-1, 0))) {
                        Downloader::YouTubeOptions options;
                        options.url = "https://www.youtube.com/watch?v=" + result.id;
                        options.isAudioOnly = true;
                        options.audioFormat = formatValues[formatIdx];
                        options.audioBitrate = "320";
                        options.embedThumbnail = true;
                        Downloader::DownloadYouTubeAdvanced(options, Settings::getInstance().outputDirectory);
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }
    }

    void RenderBatchTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("Batch Download from List"));
        ImGui::Separator();
        ImGui::Spacing();

        static char listBuffer[8192] = "";
        static int formatIdx = 0;
        static const char* formatLabels[] = { "MP3", "M4A", "FLAC", "Opus (convert if needed)", "WAV" };
        static const char* formatValues[] = { "mp3", "m4a", "flac", "opus", "wav" };
        static std::string lastResult;

        ImGui::TextWrapped(Localization::L("Enter one item per line: a video/playlist URL supported by yt-dlp, or a song title in Artist - Title format. Empty lines are skipped."));
        ImGui::Spacing();
        const float batchListHeight = std::max(100.0f, ImGui::GetContentRegionAvail().y - 180.0f);
        ImGui::InputTextMultiline(Localization::L("##batchlist"), listBuffer, sizeof(listBuffer), ImVec2(-1, batchListHeight));

        // Hitung jumlah item agar pengguna tahu berapa baris yang akan diproses.
        size_t itemCount = 0;
        {
            std::istringstream counter{std::string(listBuffer)};
            std::string line;
            while (std::getline(counter, line)) {
                const size_t first = line.find_first_not_of(" \t\r\n");
                if (first != std::string::npos) ++itemCount;
            }
        }

        ImGui::TextDisabled(Localization::L("%zu item(s) detected (up to 200 items per click)."), itemCount);
        Localization::Combo("Audio Format", &formatIdx, formatLabels, IM_ARRAYSIZE(formatLabels));
        ImGui::Spacing();

        if (ImGui::Button(Localization::L("Add all to queue"), ImVec2(260, 35))) {
            auto trimLine = [](const std::string& str) {
                const size_t b = str.find_first_not_of(" \t\r\n");
                if (b == std::string::npos) return std::string();
                const size_t e = str.find_last_not_of(" \t\r\n");
                return str.substr(b, e - b + 1);
            };

            constexpr size_t maxItems = 200;
            size_t added = 0;
            size_t duplicates = 0;
            bool reachedLimit = false;
            std::unordered_set<std::string> seen;
            std::istringstream iss{std::string(listBuffer)};
            std::string raw;
            const std::string format = formatValues[formatIdx];
            const std::string outputDir = Settings::getInstance().outputDirectory;

            while (std::getline(iss, raw)) {
                const std::string line = trimLine(raw);
                if (line.empty()) continue;
                std::string key = line;
                std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) {
                    return static_cast<char>(std::tolower(ch));
                });
                if (!seen.insert(key).second) {
                    ++duplicates;
                    continue;
                }
                if (added >= maxItems) {
                    reachedLimit = true;
                    break;
                }

                // URL goes straight to yt-dlp; plain text is searched as a song title.
                if (line.rfind("http://", 0) == 0 || line.rfind("https://", 0) == 0) {
                    Downloader::YouTubeOptions opts;
                    opts.url = line;
                    opts.isAudioOnly = true;
                    opts.audioFormat = format;
                    opts.audioBitrate = "320";
                    opts.embedThumbnail = true;
                    Downloader::DownloadYouTubeAdvanced(opts, outputDir);
                } else {
                    Downloader::MusicSearchOptions opts;
                    opts.query = line;
                    opts.format = format;
                    Downloader::DownloadMusicBySearch(opts, outputDir);
                }
                ++added;
            }

            if (added == 0) {
                lastResult = duplicates > 0
                    ? "No new items; all supplied items were duplicates."
                    : "No items could be added. Fill in the list first.";
            } else {
                lastResult = std::to_string(added) + " item(s) added to the queue";
                if (duplicates > 0) lastResult += "; " + std::to_string(duplicates) + " duplicate(s) skipped";
                if (reachedLimit) lastResult += "; the limit is 200 per click. Run again for the remaining items";
                lastResult += ".";
            }
        }

        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Clear list"), ImVec2(150, 35))) {
            listBuffer[0] = '\0';
            lastResult.clear();
        }

        if (!lastResult.empty()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", Localization::Text(lastResult).c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button(Localization::L("Open download folder"), ImVec2(200, 32))) {
            OpenOutputFolder();
        }
        ImGui::SameLine();
        ImGui::TextDisabled(Localization::L("The output folder follows the application's output directory setting."));
    }

    void RenderTikTokTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("TikTok Video Downloader (No Watermark)"));
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), Localization::L("COMING SOON"));
        ImGui::Spacing();
        ImGui::TextDisabled(Localization::L("TikTok Downloader is under development and is not available yet."));
        ImGui::Spacing();

        // Input dan tombol dinonaktifkan (abu-abu), tidak bisa diklik
        ImGui::BeginDisabled(true);
        static char tiktokBuffer[512] = "";
        ImGui::InputText(Localization::L("TikTok URL"), tiktokBuffer, sizeof(tiktokBuffer));
        static int formatIdx = 0;
        const char* tiktokFormats[] = { "Video (mp4)", "Audio MP3", "Audio M4A", "Audio FLAC", "Audio WAV" };
        Localization::Combo("Download As", &formatIdx, tiktokFormats, IM_ARRAYSIZE(tiktokFormats));
        ImGui::Spacing();
        ImGui::Button(Localization::L("Download TikTok"), ImVec2(180, 35));
        ImGui::EndDisabled();
    }

    void RenderMediaConverterTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("Media Converter Pro"));
        ImGui::TextDisabled(Localization::L("Batch conversion, codec presets, and safer process handling."));
        ImGui::Separator();
        ImGui::Spacing();

        static char inputBuffer[2048] = "";
        static std::vector<std::string> batchPaths;
        ImGui::InputText(Localization::L("Input File Path"), inputBuffer, sizeof(inputBuffer));
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Browse##InputMedia"))) {
            const std::string filePath = OpenWinFileDialog();
            if (!filePath.empty()) std::snprintf(inputBuffer, sizeof(inputBuffer), "%s", filePath.c_str());
        }

        static int formatIdx = 0;
        const char* formats[] = { "mp4", "mkv", "avi", "mov", "mp3", "wav", "flac", "aac", "m4a", "opus" };
        Localization::Combo("Target Format", &formatIdx, formats, IM_ARRAYSIZE(formats));

        static int vCodecIdx = 0;
        const char* vCodecs[] = { "libx264 (H.264)", "libx265 (HEVC)", "libvpx-vp9 (VP9)", "copy" };
        Localization::Combo("Video Codec", &vCodecIdx, vCodecs, IM_ARRAYSIZE(vCodecs));

        static int resolutionIdx = 0;
        const char* resolutions[] = { "Original Resolution", "1080p (FHD)", "720p (HD)", "480p (SD)" };
        Localization::Combo("Video Resolution", &resolutionIdx, resolutions, IM_ARRAYSIZE(resolutions));

        static int aBitrateIdx = 2;
        const char* aBitrates[] = { "320k", "256k", "192k", "128k" };
        Localization::Combo("Audio Bitrate", &aBitrateIdx, aBitrates, IM_ARRAYSIZE(aBitrates));

        static int speedIdx = 1;
        const char* speedLabels[] = { "Fastest (ultrafast)", "Fast (veryfast)", "Balanced (medium)", "Smaller file (slow)" };
        const char* speedValues[] = { "ultrafast", "veryfast", "medium", "slow" };
        Localization::Combo("Encoder Speed / Compression", &speedIdx, speedLabels, IM_ARRAYSIZE(speedLabels));
        ImGui::TextDisabled(Localization::L("Encoding presets apply to H.264/HEVC; faster presets usually produce larger files."));

        auto makeOptions = [&]() {
            MediaConverter::ConvertOptions options;
            options.inputPath = inputBuffer;
            options.outputPath = Settings::getInstance().outputDirectory;
            options.targetFormat = formats[formatIdx];
            const std::string codec = vCodecs[vCodecIdx];
            if (codec.find("libx264") != std::string::npos) options.videoCodec = "libx264";
            else if (codec.find("libx265") != std::string::npos) options.videoCodec = "libx265";
            else if (codec.find("libvpx-vp9") != std::string::npos) options.videoCodec = "libvpx-vp9";
            else options.videoCodec = "copy";
            if (resolutionIdx == 1) options.resolution = "1080p";
            else if (resolutionIdx == 2) options.resolution = "720p";
            else if (resolutionIdx == 3) options.resolution = "480p";
            else options.resolution = "original";
            options.audioBitrate = aBitrates[aBitrateIdx];
            options.encoderPreset = speedValues[speedIdx];
            return options;
        };

        ImGui::Spacing();
        if (ImGui::Button(Localization::L("Convert current file"), ImVec2(205, 34))) {
            MediaConverter::ConvertMediaAdvanced(makeOptions());
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Add to batch list"), ImVec2(210, 34))) {
            const std::string input(inputBuffer);
            if (input.empty()) {
                g_uiMessage = "Select a media file first.";
            } else {
                const auto duplicate = std::find(batchPaths.begin(), batchPaths.end(), input);
                if (duplicate != batchPaths.end()) g_uiMessage = "That file is already in the batch list.";
                else {
                    batchPaths.push_back(input);
                    g_uiMessage.clear();
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Clear batch"), ImVec2(150, 34))) batchPaths.clear();

        ImGui::Spacing();
        ImGui::Text(Localization::L("Batch conversion: %zu file"), batchPaths.size());
        const float mediaBatchHeight = std::max(80.0f, ImGui::GetContentRegionAvail().y - 115.0f);
        if (ImGui::BeginChild("MediaBatchFiles", ImVec2(0, mediaBatchHeight), true)) {
            if (batchPaths.empty()) ImGui::TextDisabled(Localization::L("Add files above to create a batch conversion list."));
            for (size_t i = 0; i < batchPaths.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TextWrapped(Localization::L("%zu. %s"), i + 1, batchPaths[i].c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton(Localization::L("Remove"))) {
                    batchPaths.erase(batchPaths.begin() + static_cast<std::ptrdiff_t>(i));
                    ImGui::PopID();
                    break;
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::BeginDisabled(batchPaths.empty());
        if (ImGui::Button(Localization::L("Convert all batch files"), ImVec2(240, 34))) {
            const auto paths = batchPaths;
            for (const auto& path : paths) {
                auto options = makeOptions();
                options.inputPath = path;
                MediaConverter::ConvertMediaAdvanced(options);
            }
            g_uiMessage = std::to_string(paths.size()) + " file(s) added to the conversion queue.";
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Open output folder"), ImVec2(170, 34))) OpenOutputFolder();
        ImGui::TextDisabled(Localization::L("Conversion output is saved in the FFmpeg_Output subfolder."));
    }

    void RenderPdfConverterTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("PDF Tools Suite"));
        ImGui::TextDisabled(Localization::L("Compress, merge, split, extract text/images, inspect metadata, and render pages."));
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextDisabled(Localization::L("Dependency status: Ghostscript %s | Poppler %s"),
            PdfConverter::IsGhostscriptAvailable() ? "ready" : "missing",
            PdfConverter::IsPopplerToolAvailable("pdfimages.exe") ? "ready" : "missing");
        if (ImGui::Button(Localization::L("Install / Update Poppler"), ImVec2(210, 31))) {
            PdfConverter::DownloadPoppler();
            g_uiMessage = "Poppler was added to the download queue. Monitor progress and logs in Queue & History.";
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Download Ghostscript installer"), ImVec2(245, 31))) {
            PdfConverter::DownloadGhostscriptInstaller();
            g_uiMessage = "The Ghostscript installer was queued. Complete the installation wizard when it opens.";
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Refresh PDF tools"), ImVec2(150, 31))) PdfConverter::RefreshDependencyStatus();
        ImGui::Spacing();

        static char pdfInputBuffer[2048] = "";
        static std::vector<std::string> pdfBatchPaths;
        static int presetIdx = 1;
        static int extraOpIdx = 0;
        static int renderDpiIdx = 1;
        const char* presetLabels[] = { "Smallest file (/screen)", "Balanced (/ebook)", "High quality (/printer)", "Prepress (/prepress)" };
        const char* presetValues[] = { "/screen", "/ebook", "/printer", "/prepress" };
        const char* extraOps[] = {
            "Extract text to TXT", "Show PDF metadata (Queue log)", "Split every page to separate PDF",
            "Render every page to PNG", "Merge PDFs from batch list"
        };
        const int dpiValues[] = { 96, 150, 200, 300 };
        const char* dpiLabels[] = { "96 DPI", "150 DPI", "200 DPI", "300 DPI" };

        ImGui::InputText(Localization::L("PDF file path"), pdfInputBuffer, sizeof(pdfInputBuffer));
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Browse##InputPDF"))) {
            const std::string filePath = OpenWinFileDialog();
            if (!filePath.empty()) std::snprintf(pdfInputBuffer, sizeof(pdfInputBuffer), "%s", filePath.c_str());
        }
        ImGui::SetNextItemWidth(300.0f);
        Localization::Combo("Compression preset", &presetIdx, presetLabels, IM_ARRAYSIZE(presetLabels));

        if (ImGui::Button(Localization::L("Compress PDF"), ImVec2(140, 32)))
            PdfConverter::CompressPdf(pdfInputBuffer, Settings::getInstance().outputDirectory, presetValues[presetIdx]);
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Extract images"), ImVec2(150, 32)))
            PdfConverter::ExtractImages(pdfInputBuffer, Settings::getInstance().outputDirectory);
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Add PDF to batch"), ImVec2(170, 32))) {
            const std::string input(pdfInputBuffer);
            if (input.empty()) g_uiMessage = "Select a PDF file first.";
            else if (std::find(pdfBatchPaths.begin(), pdfBatchPaths.end(), input) != pdfBatchPaths.end())
                g_uiMessage = "That PDF is already in the batch list.";
            else { pdfBatchPaths.push_back(input); g_uiMessage.clear(); }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text(Localization::L("Additional PDF tools"));
        ImGui::SetNextItemWidth(320.0f);
        Localization::Combo("Operation", &extraOpIdx, extraOps, IM_ARRAYSIZE(extraOps));
        if (extraOpIdx == 3) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.0f);
            Localization::Combo("DPI", &renderDpiIdx, dpiLabels, IM_ARRAYSIZE(dpiLabels));
        }
        const bool mergeMode = extraOpIdx == 4;
        ImGui::BeginDisabled(mergeMode ? pdfBatchPaths.size() < 2 : pdfInputBuffer[0] == '\0');
        if (ImGui::Button(Localization::L(mergeMode ? "Merge batch PDFs" : "Run selected PDF tool"), ImVec2(205, 32))) {
            const std::string outDir = Settings::getInstance().outputDirectory;
            const std::string input(pdfInputBuffer);
            switch (extraOpIdx) {
                case 0: PdfConverter::ExtractText(input, outDir); break;
                case 1: PdfConverter::ShowPdfInfo(input, outDir); break;
                case 2: PdfConverter::SplitPdfPages(input, outDir); break;
                case 3: PdfConverter::RenderPdfToPng(input, outDir, dpiValues[renderDpiIdx]); break;
                case 4: PdfConverter::MergePdfs(pdfBatchPaths, outDir); break;
                default: break;
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(pdfBatchPaths.empty() || mergeMode);
        if (ImGui::Button(Localization::L("Run tool for all batch PDFs"), ImVec2(230, 32))) {
            const std::string outDir = Settings::getInstance().outputDirectory;
            const auto paths = pdfBatchPaths;
            for (const auto& path : paths) {
                switch (extraOpIdx) {
                    case 0: PdfConverter::ExtractText(path, outDir); break;
                    case 1: PdfConverter::ShowPdfInfo(path, outDir); break;
                    case 2: PdfConverter::SplitPdfPages(path, outDir); break;
                    case 3: PdfConverter::RenderPdfToPng(path, outDir, dpiValues[renderDpiIdx]); break;
                    default: break;
                }
            }
            g_uiMessage = std::to_string(paths.size()) + " PDF file(s) queued for the selected operation.";
        }
        ImGui::EndDisabled();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text(Localization::L("Batch list: %zu PDF"), pdfBatchPaths.size());
        const float pdfBatchHeight = std::max(70.0f, ImGui::GetContentRegionAvail().y - 120.0f);
        if (ImGui::BeginChild("PdfBatchFiles", ImVec2(0, pdfBatchHeight), true)) {
            if (pdfBatchPaths.empty()) ImGui::TextDisabled(Localization::L("Add PDFs for compression, extraction, or merging."));
            for (size_t i = 0; i < pdfBatchPaths.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TextWrapped(Localization::L("%zu. %s"), i + 1, pdfBatchPaths[i].c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton(Localization::L("Remove"))) {
                    pdfBatchPaths.erase(pdfBatchPaths.begin() + static_cast<std::ptrdiff_t>(i));
                    ImGui::PopID();
                    break;
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::BeginDisabled(pdfBatchPaths.empty());
        if (ImGui::Button(Localization::L("Compress all batch PDFs"), ImVec2(205, 32))) {
            const auto paths = pdfBatchPaths;
            for (const auto& path : paths)
                PdfConverter::CompressPdf(path, Settings::getInstance().outputDirectory, presetValues[presetIdx]);
            g_uiMessage = std::to_string(paths.size()) + " PDF file(s) queued for compression.";
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Extract images from all"), ImVec2(205, 32))) {
            const auto paths = pdfBatchPaths;
            for (const auto& path : paths) PdfConverter::ExtractImages(path, Settings::getInstance().outputDirectory);
            g_uiMessage = std::to_string(paths.size()) + " PDF file(s) queued for image extraction.";
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Clear batch"), ImVec2(125, 32))) pdfBatchPaths.clear();
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Open PDF output"), ImVec2(155, 32))) {
            const auto folder = Core::PathFromUtf8(Settings::getInstance().outputDirectory) / L"PDF_Tools";
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            if (!ec) {
                const auto absoluteFolder = std::filesystem::absolute(folder, ec);
                if (!ec) {
                    const auto opened = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", absoluteFolder.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
                    if (opened <= 32) g_uiMessage = "Windows could not open the PDF output folder.";
                }
            }
            if (ec) g_uiMessage = "Failed to open the PDF output folder: " + ec.message();
        }
        ImGui::TextDisabled(Localization::L("Output: [download folder]/PDF_Tools. Unavailable tools can be downloaded from Settings > PDF Dependencies."));
    }

    void RenderQueueTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("Queue Manager & History"));
        ImGui::TextDisabled(Localization::L("Cancel queued/running tasks, retry failures, inspect logs, and clean up history."));
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button(Localization::L("Open download folder"), ImVec2(190, 32))) OpenOutputFolder();
        ImGui::SameLine();
        static std::string queueMessage;
        if (ImGui::Button(Localization::L("Clear all finished tasks"), ImVec2(210, 32))) {
            const size_t removed = TaskManager::getInstance().clearFinishedTasks();
            if (removed > 0) queueMessage = std::to_string(removed) + " completed/failed task(s) removed from history.";
            else queueMessage = "There are no completed tasks to remove.";
        }
        ImGui::SameLine();
        static int filterIdx = 0;
        const char* filters[] = { "Semua task", "Queued", "Running", "Completed", "Failed", "Cancelled" };
        ImGui::SetNextItemWidth(155.0f);
        Localization::Combo("Filter##queue", &filterIdx, filters, IM_ARRAYSIZE(filters));

        if (!queueMessage.empty()) ImGui::TextDisabled("%s", Localization::Text(queueMessage).c_str());
        if (!g_uiMessage.empty()) ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.30f, 1.0f), "%s", Localization::Text(g_uiMessage).c_str());

        static int selectedLog = -1;
        const std::vector<DownloadTask> tasks = TaskManager::getInstance().getTasks();
        std::vector<DownloadTask> visible;
        visible.reserve(tasks.size());
        for (const auto& task : tasks) {
            bool show = filterIdx == 0;
            if (filterIdx == 1) show = task.status == "Queued";
            else if (filterIdx == 2) show = task.status == "Running" || task.status == "Cancelling";
            else if (filterIdx == 3) show = task.status == "Completed";
            else if (filterIdx == 4) show = task.status == "Failed";
            else if (filterIdx == 5) show = task.status == "Cancelled";
            if (show) visible.push_back(task);
        }

        ImGui::TextDisabled(Localization::L("Showing %zu of %zu task(s)."), visible.size(), tasks.size());
        if (visible.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled(Localization::L(tasks.empty() ? "There are no tasks in the queue or history yet." : "No tasks match this filter."));
        } else {
            // The progress bar and Log button both fill the row height, keeping Queue rows uniform.
            const float rowHeight = ImGui::GetFrameHeight() + 4.0f;
            const float textOffsetY = (rowHeight - ImGui::GetTextLineHeight()) * 0.5f;
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(4.0f, 0.0f));
            const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
            const float queueReservedHeight = (selectedLog != -1) ? 190.0f : 8.0f;
            const float queueTableHeight = std::max(140.0f, ImGui::GetContentRegionAvail().y - queueReservedHeight);
            if (ImGui::BeginTable("QueueTable", 6, flags, ImVec2(0, queueTableHeight))) {
                ImGui::TableSetupColumn(Localization::L("ID"), ImGuiTableColumnFlags_WidthFixed, 42.0f);
                ImGui::TableSetupColumn(Localization::L("Task Name / URL"), ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn(Localization::L("Progress"), ImGuiTableColumnFlags_WidthFixed, 205.0f);
                ImGui::TableSetupColumn(Localization::L("Status"), ImGuiTableColumnFlags_WidthFixed, 92.0f);
                ImGui::TableSetupColumn(Localization::L("Log"), ImGuiTableColumnFlags_WidthFixed, 62.0f);
                ImGui::TableSetupColumn(Localization::L("Action"), ImGuiTableColumnFlags_WidthFixed, 130.0f);
                ImGui::TableHeadersRow();

                for (const auto& task : visible) {
                    ImGui::TableNextRow(ImGuiTableRowFlags_None, rowHeight);
                    ImGui::TableSetColumnIndex(0);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + textOffsetY);
                    ImGui::Text(Localization::L("%d"), task.id);

                    ImGui::TableSetColumnIndex(1);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + textOffsetY);
                    const std::string localizedTaskName = Localization::Text(task.name);
                    ImGui::TextUnformatted(localizedTaskName.c_str());

                    ImGui::TableSetColumnIndex(2);
                    float fraction = 0.0f;
                    char overlay[40] = {};
                    if (task.status == "Completed") {
                        fraction = 1.0f;
                        std::snprintf(overlay, sizeof(overlay), "100%%");
                    } else if (task.status == "Failed") {
                        std::snprintf(overlay, sizeof(overlay), "Failed");
                    } else if (task.status == "Cancelled") {
                        std::snprintf(overlay, sizeof(overlay), "Cancelled");
                    } else if (task.progress >= 0) {
                        fraction = task.progress / 100.0f;
                        std::snprintf(overlay, sizeof(overlay), "%d%%", task.progress);
                    } else if (task.status == "Queued") {
                        std::snprintf(overlay, sizeof(overlay), "Waiting...");
                    } else if (task.status == "Cancelling") {
                        std::snprintf(overlay, sizeof(overlay), "Stopping...");
                    } else {
                        std::snprintf(overlay, sizeof(overlay), "Running...");
                    }
                    const std::string localizedOverlay = Localization::Text(overlay);
                    ImGui::ProgressBar(fraction, ImVec2(-1.0f, rowHeight), localizedOverlay.c_str());
                    if (ImGui::IsItemHovered() && !task.progressInfo.empty()) {
                        ImGui::SetNextWindowSizeConstraints(ImVec2(320.0f, 60.0f), ImVec2(800.0f, 600.0f));
                        ImGui::BeginTooltip();
                        ImGui::TextWrapped("%s", Localization::Text(task.progressInfo).c_str());
                        ImGui::EndTooltip();
                    }

                    ImGui::TableSetColumnIndex(3);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + textOffsetY);
                    if (task.status == "Queued") ImGui::TextDisabled(Localization::L("Queued"));
                    else if (task.status == "Running") ImGui::TextColored(ImVec4(1.0f, 0.76f, 0.25f, 1.0f), Localization::L("Running"));
                    else if (task.status == "Cancelling") ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f), Localization::L("Cancelling"));
                    else if (task.status == "Completed") ImGui::TextColored(ImVec4(0.22f, 0.80f, 0.40f, 1.0f), Localization::L("Completed"));
                    else if (task.status == "Cancelled") ImGui::TextDisabled(Localization::L("Cancelled"));
                    else ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.30f, 1.0f), Localization::L("Failed"));

                    ImGui::TableSetColumnIndex(4);
                    ImGui::PushID(task.id);
                    const bool isSelected = (selectedLog == task.id);
                    ImGui::Button(Localization::L(isSelected ? "Close" : "Log"), ImVec2(-1.0f, rowHeight));
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedLog = isSelected ? -1 : task.id;

                    ImGui::TableSetColumnIndex(5);
                    const bool canCancel = task.status == "Queued" || task.status == "Running" || task.status == "Cancelling";
                    const bool canRetry = task.status == "Failed" || task.status == "Cancelled";
                    const bool canRemove = task.status == "Completed" || task.status == "Failed" || task.status == "Cancelled";
                    if (canCancel) {
                        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (rowHeight - ImGui::GetFrameHeight()) * 0.5f);
                        const bool cancelling = task.status == "Cancelling";
                        ImGui::BeginDisabled(cancelling);
                        if (ImGui::SmallButton(Localization::L(cancelling ? "Stopping..." : "Cancel")) && !cancelling)
                            TaskManager::getInstance().cancelTask(task.id);
                        ImGui::EndDisabled();
                    } else {
                        if (canRetry) {
                            if (ImGui::SmallButton(Localization::L("Retry"))) TaskManager::getInstance().retryTask(task.id);
                            ImGui::SameLine();
                        }
                        if (canRemove && ImGui::SmallButton(Localization::L("Remove"))) {
                            if (TaskManager::getInstance().removeTask(task.id) && selectedLog == task.id)
                                selectedLog = -1;
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
        }

        if (selectedLog != -1) {
            const auto currentTasks = TaskManager::getInstance().getTasks();
            const auto selected = std::find_if(currentTasks.begin(), currentTasks.end(),
                [](const DownloadTask& task) { return task.id == selectedLog; });
            if (selected == currentTasks.end()) {
                selectedLog = -1;
            } else {
                ImGui::Spacing();
                ImGui::Separator();
                const std::string selectedTaskName = Localization::Text(selected->name);
                ImGui::Text(Localization::L("Task log #%d — %s"), selected->id, selectedTaskName.c_str());
                if (ImGui::Button(Localization::L("Copy log"))) {
                    const std::string localizedLog = Localization::Text(selected->log);
                    ImGui::SetClipboardText(localizedLog.c_str());
                }
                ImGui::SameLine();
                if (ImGui::Button(Localization::L("Close log panel"))) selectedLog = -1;
                ImGui::BeginChild("TaskLogPanel", ImVec2(0, 135), true,
                    ImGuiWindowFlags_HorizontalScrollbar);
                ImGui::PushTextWrapPos(0.0f);
                const std::string selectedLogText = Localization::Text(selected->log.empty() ? "(no output yet)" : selected->log);
                ImGui::TextUnformatted(selectedLogText.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndChild();
            }
        }
    }

    void RenderSettingsTab() {
        ImGui::Spacing();
        ImGui::Text(Localization::L("Settings & Dependency Manager"));
        ImGui::Separator();
        ImGui::Spacing();

        auto& settings = Settings::getInstance();
        static int languageIndex = (Settings::getInstance().language == "id-ID") ? 1 : 0;
        const char* languageOptions[] = { "English (United States)", "Bahasa Indonesia" };
        if (Localization::Combo("Language", &languageIndex, languageOptions, IM_ARRAYSIZE(languageOptions))) {
            settings.language = (languageIndex == 1) ? "id-ID" : "en-US";
            if (!settings.save()) g_uiMessage = "Failed to save language preference to settings.ini.";
        }
        ImGui::SameLine();
        ImGui::TextDisabled(Localization::L("The language change applies immediately."));
        ImGui::Separator();
        static char dirBuffer[2048] = {};
        static std::string lastSyncedDirectory;
        if (lastSyncedDirectory != settings.outputDirectory) {
            std::snprintf(dirBuffer, sizeof(dirBuffer), "%s", settings.outputDirectory.c_str());
            lastSyncedDirectory = settings.outputDirectory;
        }

        ImGui::Text(Localization::L("Download output directory"));
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText(Localization::L("##outputDirectory"), dirBuffer, sizeof(dirBuffer));
        if (ImGui::Button(Localization::L("Choose folder..."), ImVec2(145, 32))) {
            const std::string selected = BrowseForFolder();
            if (!selected.empty()) std::snprintf(dirBuffer, sizeof(dirBuffer), "%s", selected.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Apply folder"), ImVec2(155, 32))) {
            const std::string candidate(dirBuffer);
            if (candidate.find_first_of("\r\n") != std::string::npos || candidate.empty()) {
                g_uiMessage = "The folder path is invalid.";
            } else {
                std::error_code ec;
                std::filesystem::create_directories(Core::PathFromUtf8(candidate), ec);
                if (ec) g_uiMessage = "Failed to create folder: " + ec.message();
                else {
                    settings.outputDirectory = candidate;
                    lastSyncedDirectory = candidate;
                    if (settings.save()) g_uiMessage.clear();
                    else g_uiMessage = "Folder changed, but settings.ini could not be saved.";
                }
            }
        }

        ImGui::Spacing();
        bool darkMode = settings.darkMode;
        if (ImGui::Checkbox(Localization::L("Use modern dark theme"), &darkMode)) {
            settings.darkMode = darkMode;
            if (darkMode) Theme::ApplyModernDarkStyle();
            else Theme::ApplyModernLightStyle();
            if (!settings.save()) g_uiMessage = "Failed to save settings.ini.";
        }

        bool checkUpdates = settings.checkForUpdatesOnStartup;
        if (ImGui::Checkbox(Localization::L("Check latest yt-dlp release on startup"), &checkUpdates)) {
            settings.checkForUpdatesOnStartup = checkUpdates;
            if (!settings.save()) g_uiMessage = "Failed to save settings.ini.";
        }

        bool minimizeToTray = settings.minimizeToTray;
        if (ImGui::Checkbox(Localization::L("Minimize to system tray when closing/minimizing"), &minimizeToTray)) {
            settings.minimizeToTray = minimizeToTray;
            TrayIcon::SetEnabled(minimizeToTray);
            if (settings.save()) {
                g_uiMessage = minimizeToTray
                    ? "System tray is enabled. Close/minimize the window to hide the app; right-click the tray icon to exit."
                    : "System tray is disabled.";
            } else g_uiMessage = "Failed to save settings.ini.";
        }

        int workerLimit = TaskManager::getInstance().getWorkerLimit();
        if (ImGui::SliderInt(Localization::L("Concurrent tasks"), &workerLimit, 1, 4, Localization::L("%d task"))) {
            settings.threadLimit = workerLimit;
            TaskManager::getInstance().setWorkerLimit(workerLimit);
            if (!settings.save()) g_uiMessage = "Failed to save settings.ini.";
        }
        ImGui::TextDisabled(Localization::L("Concurrency limits apply without recreating the worker pool. A limit of 2 is balanced for most connections."));
        if (ImGui::Button(Localization::L("Save settings"), ImVec2(170, 32))) {
            if (settings.save()) g_uiMessage = "Settings saved successfully.";
            else g_uiMessage = "Failed to save settings.ini. Make sure the application folder is writable.";
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text(Localization::L("Dependency status"));
        const Downloader::ToolStatus tools = Downloader::GetToolStatus();
        ImGui::BulletText(Localization::L("yt-dlp.exe: %s"), tools.ytDlpVersion.empty() ? Localization::L("not found") : tools.ytDlpVersion.c_str());
        if (!tools.ytDlpLatest.empty() && !tools.ytDlpVersion.empty()) {
            if (tools.ytDlpLatest == tools.ytDlpVersion)
                ImGui::TextColored(ImVec4(0.22f, 0.80f, 0.40f, 1.0f), Localization::L("yt-dlp is already up to date."));
            else
                ImGui::TextColored(ImVec4(1.0f, 0.76f, 0.25f, 1.0f), Localization::L("Latest yt-dlp version: %s"), tools.ytDlpLatest.c_str());
        } else if (settings.checkForUpdatesOnStartup && !tools.ytDlpVersion.empty()) {
            ImGui::TextDisabled(Localization::L("The latest version could not be verified; check your internet connection."));
        }
        ImGui::BulletText(Localization::L("FFmpeg: %s"), tools.ffmpegVersion.empty() ? Localization::L("not found") : tools.ffmpegVersion.c_str());
        ImGui::BulletText(Localization::L("Ghostscript (PDF compress): %s"), PdfConverter::IsGhostscriptAvailable() ? Localization::L("detected") : Localization::L("not detected"));
        ImGui::BulletText(Localization::L("Poppler pdfimages (extract images): %s"), PdfConverter::IsPopplerToolAvailable("pdfimages.exe") ? Localization::L("detected") : Localization::L("not detected"));
        ImGui::BulletText(Localization::L("Poppler pdfunite (merge): %s"), PdfConverter::IsPopplerToolAvailable("pdfunite.exe") ? Localization::L("detected") : Localization::L("not detected"));
        ImGui::BulletText(Localization::L("Poppler pdftotext (extract text): %s"), PdfConverter::IsPopplerToolAvailable("pdftotext.exe") ? Localization::L("detected") : Localization::L("not detected"));
        if (ImGui::Button(Localization::L("Refresh status"), ImVec2(155, 32))) {
            PdfConverter::RefreshDependencyStatus();
            Downloader::RefreshToolStatusAsync(true);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text(Localization::L("PDF Dependencies"));
        ImGui::TextDisabled(Localization::L("Poppler is unpacked into tools/poppler. Ghostscript's official 64-bit installer is downloaded and launched separately."));
        ImGui::BulletText(Localization::L("Ghostscript: %s"), PdfConverter::IsGhostscriptAvailable() ? Localization::L("installed / detected") : Localization::L("not detected"));
        ImGui::BulletText(Localization::L("Poppler pdfimages / pdfunite / pdftotext: %s"),
            (PdfConverter::IsPopplerToolAvailable("pdfimages.exe") &&
             PdfConverter::IsPopplerToolAvailable("pdfunite.exe") &&
             PdfConverter::IsPopplerToolAvailable("pdftotext.exe")) ? Localization::L("installed / detected") : Localization::L("not detected"));
        if (ImGui::Button(Localization::L("Download / Install Poppler"), ImVec2(235, 36))) {
            PdfConverter::DownloadPoppler();
            g_uiMessage = "Poppler was added to the download queue. Monitor progress and logs in Queue & History.";
        }
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Download Ghostscript 64-bit installer"), ImVec2(270, 36))) {
            PdfConverter::DownloadGhostscriptInstaller();
            g_uiMessage = "The official Ghostscript installer was added to the queue. Follow the installation wizard after downloading.";
        }
        if (ImGui::Button(Localization::L("Open PDF dependency folder"), ImVec2(220, 32))) {
            const auto folder = Core::PathFromUtf8(PdfConverter::PopplerInstallLocation()).parent_path();
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            if (!ec) {
                const auto absoluteFolder = std::filesystem::absolute(folder, ec);
                if (!ec) {
                    const auto opened = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", absoluteFolder.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
                    if (opened <= 32) g_uiMessage = "Windows could not open the dependency folder.";
                }
            }
            if (ec) g_uiMessage = "Failed to open the dependency folder: " + ec.message();
        }
        ImGui::TextDisabled(Localization::L("Downloading requires internet access. Downloader tasks can be cancelled from Queue & History."));

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text(Localization::L("Portable binaries"));
        if (ImGui::Button(Localization::L("Download / Update yt-dlp.exe"), ImVec2(220, 35))) Downloader::DownloadBinaries();
        ImGui::SameLine();
        if (ImGui::Button(Localization::L("Download / Update FFmpeg"), ImVec2(220, 35))) Downloader::DownloadFFmpeg();
        ImGui::TextDisabled(Localization::L("Updater downloads into the application folder. Use these buttons only when the network connection is stable."));

    }

} // namespace AppUI
