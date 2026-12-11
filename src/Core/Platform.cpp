#include "Core/Platform.h"
#include "Core/PathUtils.h"
#include "Core/ProcessUtils.h"

#include <cerrno>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

namespace Core {
#if defined(_WIN32)
    namespace {
        std::wstring ToWide(const std::string& text) {
            return PathFromUtf8(text).wstring();
        }

        std::wstring QuoteArg(const std::wstring& arg) {
            if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
                return arg;

            std::wstring out(1, L'"');
            size_t backslashes = 0;
            for (wchar_t ch : arg) {
                if (ch == L'\\') {
                    ++backslashes;
                    continue;
                }
                if (ch == L'"') {
                    out.append(backslashes * 2 + 1, L'\\');
                    out.push_back(L'"');
                } else {
                    out.append(backslashes, L'\\');
                    out.push_back(ch);
                }
                backslashes = 0;
            }
            out.append(backslashes * 2, L'\\');
            out.push_back(L'"');
            return out;
        }
    }
#endif

    std::filesystem::path ExecutableDirectory() {
#if defined(_WIN32)
        wchar_t buffer[32768] = {};
        const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
        if (length == 0 || length >= std::size(buffer)) return std::filesystem::current_path();
        return std::filesystem::path(buffer).parent_path();
#elif defined(__APPLE__)
        char buffer[4096] = {};
        uint32_t size = static_cast<uint32_t>(sizeof(buffer));
        if (_NSGetExecutablePath(buffer, &size) != 0) return std::filesystem::current_path();
        std::error_code ec;
        const auto resolved = std::filesystem::weakly_canonical(buffer, ec);
        return ec ? std::filesystem::path(buffer).parent_path() : resolved.parent_path();
#else
        char buffer[4096] = {};
        const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
        if (length <= 0) return std::filesystem::current_path();
        buffer[length] = '\0';
        return std::filesystem::path(buffer).parent_path();
#endif
    }

    namespace {
        std::filesystem::path UserDataDirectory() {
#if defined(_WIN32)
            return {};
#else
            if (const char* dataHome = std::getenv("XDG_DATA_HOME"); dataHome && *dataHome)
                return std::filesystem::path(dataHome) / "all-in-one-tool";
            if (const char* home = std::getenv("HOME"); home && *home)
                return std::filesystem::path(home) / ".local" / "share" / "all-in-one-tool";
            return {};
#endif
        }
    }

    void UseExecutableDirectoryAsWorkingDirectory() {
        if (const char* overrideDirectory = std::getenv("ALLINONE_DATA_DIR")) {
            if (overrideDirectory && *overrideDirectory) {
                std::error_code ec;
                std::filesystem::create_directories(overrideDirectory, ec);
                std::filesystem::current_path(overrideDirectory, ec);
                if (!ec) return;
            }
        }

        const auto directory = ExecutableDirectory();
        if (directory.empty()) return;

        std::error_code ec;
#if defined(_WIN32)
        std::filesystem::current_path(directory, ec);
#else
        const bool writable = access(directory.c_str(), W_OK) == 0;
        if (writable) {
            std::filesystem::current_path(directory, ec);
            if (!ec) return;
        }

        const auto dataDirectory = UserDataDirectory();
        if (!dataDirectory.empty()) {
            std::filesystem::create_directories(dataDirectory, ec);
            std::filesystem::current_path(dataDirectory, ec);
            if (!ec) return;
        }

        std::filesystem::current_path(directory, ec);
#endif
    }

    std::string YtDlpExecutable() {
#if defined(_WIN32)
        return "yt-dlp.exe";
#else
        return "yt-dlp";
#endif
    }

    std::string FFmpegExecutable() {
#if defined(_WIN32)
        return "ffmpeg.exe";
#else
        return "ffmpeg";
#endif
    }

    std::string FfprobeExecutable() {
#if defined(_WIN32)
        return "ffprobe.exe";
#else
        return "ffprobe";
#endif
    }

    std::string GhostscriptExecutable() {
#if defined(_WIN32)
        return "gswin64c.exe";
#else
        return "gs";
#endif
    }

    std::string PopplerExecutable(const std::string& baseName) {
#if defined(_WIN32)
        return baseName + ".exe";
#else
        return baseName;
#endif
    }

    bool LaunchDetached(const std::vector<std::string>& args) {
        if (args.empty() || args.front().empty()) return false;

#if defined(_WIN32)
        std::wstring commandLine;
        for (size_t i = 0; i < args.size(); ++i) {
            if (i != 0) commandLine.push_back(L' ');
            commandLine += QuoteArg(ToWide(args[i]));
        }
        std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
        mutableCommand.push_back(L'\0');

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        const BOOL started = CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr,
            FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
        if (!started) return false;
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
#else
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);

        const pid_t child = fork();
        if (child < 0) return false;
        if (child == 0) {
            const pid_t grandchild = fork();
            if (grandchild < 0) _exit(127);
            if (grandchild == 0) {
                setsid();
                execvp(argv[0], argv.data());
                _exit(127);
            }
            _exit(0);
        }

        int status = 0;
        while (waitpid(child, &status, 0) < 0) {
            if (errno != EINTR) return false;
        }
        return true;
#endif
    }

    bool OpenWithDefaultApplication(const std::filesystem::path& path) {
#if defined(_WIN32)
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(
            nullptr, L"open", path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        return result > 32;
#elif defined(__APPLE__)
        return LaunchDetached({"open", PathToUtf8(path)});
#else
        return LaunchDetached({"xdg-open", PathToUtf8(path)});
#endif
    }

    std::string ChooseFile(const std::string& title, bool pdfOnly) {
#if defined(_WIN32)
        OPENFILENAMEW dialog{};
        wchar_t file[2048] = {};
        const std::wstring wideTitle = ToWide(title);
        dialog.lStructSize = sizeof(dialog);
        dialog.lpstrFile = file;
        dialog.nMaxFile = static_cast<DWORD>(std::size(file));
        dialog.lpstrFilter = pdfOnly
            ? L"PDF Files\0*.pdf\0All Files\0*.*\0"
            : L"All Files\0*.*\0Media Files\0*.mp4;*.mkv;*.avi;*.mov;*.mp3;*.wav;*.flac;*.aac;*.m4a;*.opus\0PDF Files\0*.pdf\0";
        dialog.lpstrTitle = wideTitle.empty() ? nullptr : wideTitle.c_str();
        dialog.nFilterIndex = 1;
        dialog.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&dialog) != TRUE) return {};
        return PathToUtf8(std::filesystem::path(file));
#else
        std::vector<std::string> output;
        auto collect = [&output](const std::string& line) { output.push_back(line); };
        auto run = [&](const std::vector<std::string>& args, int& exitCode) {
            output.clear();
            exitCode = RunProcessCapture(args, collect);
            if (exitCode == 0 && !output.empty()) return output.front();
            return std::string();
        };

        std::vector<std::string> zenity = {"zenity", "--file-selection"};
        if (!title.empty()) {
            zenity.push_back("--title");
            zenity.push_back(title);
        }
        if (pdfOnly) {
            zenity.push_back("--file-filter");
            zenity.push_back("PDF files | *.pdf");
        }
        int exitCode = 0;
        if (std::string selected = run(zenity, exitCode); !selected.empty()) return selected;
        if (exitCode != -1) return {};

        std::vector<std::string> kdialog = {"kdialog"};
        if (!title.empty()) {
            kdialog.push_back("--title");
            kdialog.push_back(title);
        }
        kdialog.push_back("--getopenfilename");
        kdialog.push_back(std::filesystem::current_path().string());
        kdialog.push_back(pdfOnly ? "*.pdf|PDF files" : "*|All files");
        return run(kdialog, exitCode);
#endif
    }

    std::string ChooseFolder(const std::string& title) {
#if defined(_WIN32)
        const HRESULT coResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const bool shouldUninitialize = (coResult == S_OK || coResult == S_FALSE);

        BROWSEINFOW browse{};
        const std::wstring wideTitle = ToWide(title);
        browse.lpszTitle = wideTitle.empty() ? nullptr : wideTitle.c_str();
        browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&browse);
        std::string result;
        if (item) {
            wchar_t folder[32768] = {};
            if (SHGetPathFromIDListW(item, folder)) {
                result = PathToUtf8(std::filesystem::path(folder));
            }
            CoTaskMemFree(item);
        }

        if (shouldUninitialize) CoUninitialize();
        return result;
#else
        std::vector<std::string> output;
        auto collect = [&output](const std::string& line) { output.push_back(line); };
        auto run = [&](const std::vector<std::string>& args, int& exitCode) {
            output.clear();
            exitCode = RunProcessCapture(args, collect);
            if (exitCode == 0 && !output.empty()) return output.front();
            return std::string();
        };

        std::vector<std::string> zenity = {"zenity", "--file-selection", "--directory"};
        if (!title.empty()) {
            zenity.push_back("--title");
            zenity.push_back(title);
        }
        int exitCode = 0;
        if (std::string selected = run(zenity, exitCode); !selected.empty()) return selected;
        if (exitCode != -1) return {};

        std::vector<std::string> kdialog = {"kdialog"};
        if (!title.empty()) {
            kdialog.push_back("--title");
            kdialog.push_back(title);
        }
        kdialog.push_back("--getexistingdirectory");
        kdialog.push_back(std::filesystem::current_path().string());
        return run(kdialog, exitCode);
#endif
    }
}
