#include "Modules/MediaConverter.h"
#include "Core/PathUtils.h"
#include "Core/Platform.h"
#include "Core/ProcessUtils.h"
#include "Core/TaskManager.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace MediaConverter {
    namespace {
        bool IsSimpleOption(const std::string& value) {
            if (value.empty()) return true;
            return std::all_of(value.begin(), value.end(), [](unsigned char ch) {
                return std::isalnum(ch) || ch == '_' || ch == '-' || ch == '.';
            });
        }

        void EnqueueFailed(const std::string& taskName, const std::string& reason) {
            TaskManager::getInstance().enqueueTask(taskName, [reason](int taskId) {
                TaskManager::getInstance().appendTaskLog(taskId, reason);
                TaskManager::getInstance().updateTaskStatus(taskId, "Failed");
            });
        }

        bool IsAudioTarget(const std::string& format) {
            return format == "mp3" || format == "wav" || format == "flac" ||
                format == "aac" || format == "m4a" || format == "opus";
        }

        bool IsAllowedTarget(const std::string& format) {
            return format == "mp4" || format == "mkv" || format == "avi" ||
                format == "mov" || IsAudioTarget(format);
        }

        bool IsActiveStatus(const std::string& status) {
            return status == "Queued" || status == "Running" || status == "Cancelling";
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
    }

    void ConvertMediaAdvanced(const ConvertOptions& options) {
        if (options.inputPath.empty() || options.outputPath.empty() || options.targetFormat.empty()) {
            EnqueueFailed("FFmpeg Convert", "Input, output, or target format has not been specified.");
            return;
        }
        if (!IsAllowedTarget(options.targetFormat)) {
            EnqueueFailed("FFmpeg Convert", "Unsupported output format: " + options.targetFormat);
            return;
        }
        if (!IsSimpleOption(options.audioBitrate) || !IsSimpleOption(options.videoBitrate) ||
            !IsSimpleOption(options.videoCodec) || !IsSimpleOption(options.audioCodec) ||
            (options.encoderPreset != "ultrafast" && options.encoderPreset != "veryfast" &&
             options.encoderPreset != "medium" && options.encoderPreset != "slow")) {
            EnqueueFailed("FFmpeg Convert", "Codec or bitrate contains invalid characters.");
            return;
        }

        const std::filesystem::path inputPath = Core::PathFromUtf8(options.inputPath);
        const std::string baseFilename = Core::PathToUtf8(inputPath.stem());
        const std::string taskName = "FFmpeg Convert: " + baseFilename + " -> " + options.targetFormat;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(inputPath, ec) || ec) {
            EnqueueFailed(taskName, "Input file was not found or cannot be read.");
            return;
        }

        const std::filesystem::path outputRoot = Core::PathFromUtf8(options.outputPath);
        const std::filesystem::path outputDir = outputRoot / "FFmpeg_Output";
        std::filesystem::create_directories(outputDir, ec);
        if (ec) {
            EnqueueFailed(taskName, "Failed to create output folder: " + ec.message());
            return;
        }

        const std::filesystem::path baseOutputPath = outputDir /
            Core::PathFromUtf8(baseFilename + "." + options.targetFormat);
        auto [uniqueTaskName, outputPath] = MakeUniqueActiveTarget(taskName, baseOutputPath);
        const std::string inputUtf8 = Core::PathToUtf8(inputPath);
        const std::string outputUtf8 = Core::PathToUtf8(outputPath);
        const bool isAudio = IsAudioTarget(options.targetFormat);

        TaskManager::getInstance().enqueueTask(uniqueTaskName,
            [options, inputUtf8, outputUtf8, isAudio](int taskId) {
                std::vector<std::string> args = {
                    Core::FFmpegExecutable(), "-hide_banner", "-nostdin", "-y", "-threads", "0", "-i", inputUtf8
                };

                if (isAudio) {
                    args.push_back("-vn");
                    if (options.targetFormat == "mp3") {
                        args.insert(args.end(), {"-c:a", "libmp3lame", "-b:a", options.audioBitrate});
                    } else if (options.targetFormat == "m4a" || options.targetFormat == "aac") {
                        args.insert(args.end(), {"-c:a", "aac", "-b:a", options.audioBitrate});
                    } else if (options.targetFormat == "flac") {
                        args.insert(args.end(), {"-c:a", "flac"});
                    } else if (options.targetFormat == "opus") {
                        args.insert(args.end(), {"-c:a", "libopus", "-b:a", options.audioBitrate});
                    } else if (options.targetFormat == "wav") {
                        args.insert(args.end(), {"-c:a", "pcm_s16le"});
                    }
                } else {
                    std::string videoCodec = options.videoCodec;
                    const bool wantsScale = options.resolution == "1080p" ||
                        options.resolution == "720p" || options.resolution == "480p";
                    if (videoCodec == "copy" && wantsScale) {
                        videoCodec = "libx264";
                        TaskManager::getInstance().appendTaskLog(taskId,
                            "Video codec changed to libx264 because scaling requires re-encoding.");
                    }
                    if (!videoCodec.empty()) args.insert(args.end(), {"-c:v", videoCodec});
                    if (videoCodec == "libx264" || videoCodec == "libx265")
                        args.insert(args.end(), {"-preset", options.encoderPreset});
                    if (!options.audioCodec.empty()) args.insert(args.end(), {"-c:a", options.audioCodec});
                    if (!options.videoBitrate.empty() && videoCodec != "copy")
                        args.insert(args.end(), {"-b:v", options.videoBitrate});
                    if (!options.audioBitrate.empty() && options.audioCodec != "copy")
                        args.insert(args.end(), {"-b:a", options.audioBitrate});

                    if (options.resolution == "1080p") args.insert(args.end(), {"-vf", "scale=-2:1080"});
                    else if (options.resolution == "720p") args.insert(args.end(), {"-vf", "scale=-2:720"});
                    else if (options.resolution == "480p") args.insert(args.end(), {"-vf", "scale=-2:480"});
                }

                args.push_back(outputUtf8);
                const int result = Core::RunProcessCapture(args,
                    [taskId](const std::string& line) {
                        TaskManager::getInstance().appendTaskLog(taskId, line);
                    }, taskId);

                if (result == 0) {
                    TaskManager::getInstance().setTaskProgress(taskId, 100);
                    TaskManager::getInstance().updateTaskStatus(taskId, "Completed");
                } else if (result == -2) {
                    TaskManager::getInstance().appendTaskLog(taskId, "Conversion cancelled by user.");
                    TaskManager::getInstance().updateTaskStatus(taskId, "Cancelled");
                } else {
                    if (result == -1) {
                        TaskManager::getInstance().appendTaskLog(taskId,
                            "Failed to run " + Core::FFmpegExecutable() +
                            ". Make sure FFmpeg is available in the application folder or PATH.");
                    } else {
                        TaskManager::getInstance().appendTaskLog(taskId,
                            "FFmpeg exited with code " + std::to_string(result) + ". Review the log above.");
                    }
                    TaskManager::getInstance().updateTaskStatus(taskId, "Failed");
                }
            });
    }
}
