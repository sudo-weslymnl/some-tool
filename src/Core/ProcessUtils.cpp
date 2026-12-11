#include "Core/ProcessUtils.h"
#include "Core/TaskManager.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace Core {
    namespace {
        void EmitLines(std::string& pending,
                       const std::function<void(const std::string&)>& onLine) {
            size_t pos = std::string::npos;
            while ((pos = pending.find_first_of("\r\n")) != std::string::npos) {
                std::string line = pending.substr(0, pos);
                size_t consumed = pos + 1;
                if (pending[pos] == '\r' && consumed < pending.size() && pending[consumed] == '\n')
                    ++consumed;
                pending.erase(0, consumed);
                if (!line.empty() && onLine) onLine(line);
            }
        }

#if defined(_WIN32)
        std::wstring Utf8ToWide(const std::string& value) {
            if (value.empty()) return {};
            const int required = MultiByteToWideChar(CP_UTF8, 0, value.data(),
                static_cast<int>(value.size()), nullptr, 0);
            if (required <= 0) return {};
            std::wstring result(static_cast<size_t>(required), L'\0');
            if (MultiByteToWideChar(CP_UTF8, 0, value.data(),
                static_cast<int>(value.size()), result.data(), required) <= 0) {
                return {};
            }
            return result;
        }

        std::wstring QuoteArg(const std::wstring& arg) {
            if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
                return arg;

            std::wstring out(1, L'\"');
            size_t backslashes = 0;
            for (wchar_t ch : arg) {
                if (ch == L'\\') {
                    ++backslashes;
                    continue;
                }
                if (ch == L'\"') {
                    out.append(backslashes * 2 + 1, L'\\');
                    out.push_back(L'\"');
                } else {
                    out.append(backslashes, L'\\');
                    out.push_back(ch);
                }
                backslashes = 0;
            }
            out.append(backslashes * 2, L'\\');
            out.push_back(L'\"');
            return out;
        }
#else
        std::string ResolveLocalExecutable(const std::string& program) {
            if (program.empty() || program.find('/') != std::string::npos) return program;
            std::error_code ec;
            const auto candidate = std::filesystem::current_path(ec) / program;
            if (ec || !std::filesystem::is_regular_file(candidate, ec) || ec) return program;
            if (access(candidate.c_str(), X_OK) != 0) return program;
            return candidate.string();
        }

        void DrainAvailable(int fd, std::string& pending, bool& eof,
                            const std::function<void(const std::string&)>& onLine) {
            char buffer[4096];
            for (;;) {
                const ssize_t readBytes = read(fd, buffer, sizeof(buffer));
                if (readBytes > 0) {
                    pending.append(buffer, static_cast<size_t>(readBytes));
                    EmitLines(pending, onLine);
                    continue;
                }
                if (readBytes == 0) {
                    eof = true;
                    return;
                }
                if (errno == EINTR) continue;
                return;
            }
        }
#endif
    }

    int RunProcessCapture(const std::vector<std::string>& args,
                          const std::function<void(const std::string&)>& onLine,
                          int taskId,
                          const std::function<bool()>& shouldCancel) {
        if (args.empty() || args.front().empty()) return -1;

#if defined(_WIN32)
        std::wstring commandLine;
        for (size_t i = 0; i < args.size(); ++i) {
            const std::wstring wide = Utf8ToWide(args[i]);
            if (wide.empty() && !args[i].empty()) return -1;
            if (i != 0) commandLine.push_back(L' ');
            commandLine += QuoteArg(wide);
        }
        std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
        mutableCommand.push_back(L'\0');

        SECURITY_ATTRIBUTES security{};
        security.nLength = sizeof(security);
        security.bInheritHandle = TRUE;

        HANDLE readPipe = nullptr;
        HANDLE writePipe = nullptr;
        if (!CreatePipe(&readPipe, &writePipe, &security, 0)) return -1;
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

        HANDLE nullInput = CreateFileW(L"NUL", GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE, &security, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = writePipe;
        startup.hStdError = writePipe;
        startup.hStdInput = (nullInput != INVALID_HANDLE_VALUE) ? nullInput : nullptr;

        PROCESS_INFORMATION process{};
        const BOOL started = CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr,
            TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr, nullptr,
            &startup, &process);

        CloseHandle(writePipe);
        if (nullInput != INVALID_HANDLE_VALUE) CloseHandle(nullInput);
        if (!started) {
            CloseHandle(readPipe);
            return -1;
        }

        std::string pending;
        char buffer[4096];
        bool cancelled = false;
        bool terminateSent = false;
        DWORD exitCode = 1;

        for (;;) {
            const bool taskCancelled = taskId >= 0 &&
                TaskManager::getInstance().isCancellationRequested(taskId);
            const bool ownerCancelled = shouldCancel && shouldCancel();
            if (!terminateSent && (taskCancelled || ownerCancelled)) {
                cancelled = true;
                terminateSent = true;
                TerminateProcess(process.hProcess, 0xC000013A);
            }

            DWORD available = 0;
            if (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
                const DWORD toRead = std::min<DWORD>(available, static_cast<DWORD>(sizeof(buffer)));
                DWORD readBytes = 0;
                if (ReadFile(readPipe, buffer, toRead, &readBytes, nullptr) && readBytes > 0) {
                    pending.append(buffer, readBytes);
                    EmitLines(pending, onLine);
                    continue;
                }
            }

            const DWORD waitResult = WaitForSingleObject(process.hProcess, 30);
            if (waitResult == WAIT_OBJECT_0) {
                DWORD remaining = 0;
                while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &remaining, nullptr) && remaining > 0) {
                    const DWORD toRead = std::min<DWORD>(remaining, static_cast<DWORD>(sizeof(buffer)));
                    DWORD readBytes = 0;
                    if (!ReadFile(readPipe, buffer, toRead, &readBytes, nullptr) || readBytes == 0) break;
                    pending.append(buffer, readBytes);
                    EmitLines(pending, onLine);
                }
                break;
            }
            if (waitResult == WAIT_FAILED) {
                TerminateProcess(process.hProcess, 1);
                WaitForSingleObject(process.hProcess, INFINITE);
                break;
            }
        }

        if (!pending.empty() && onLine) onLine(pending);
        GetExitCodeProcess(process.hProcess, &exitCode);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
        CloseHandle(readPipe);

        if (cancelled) return -2;
        return static_cast<int>(exitCode);
#else
        int pipes[2] = {-1, -1};
        if (pipe(pipes) != 0) return -1;

        int errorPipe[2] = {-1, -1};
        const bool hasErrorPipe = pipe(errorPipe) == 0;
        if (hasErrorPipe) fcntl(errorPipe[1], F_SETFD, FD_CLOEXEC);

        const std::string program = ResolveLocalExecutable(args.front());
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        argv.push_back(const_cast<char*>(program.c_str()));
        for (size_t i = 1; i < args.size(); ++i) {
            argv.push_back(const_cast<char*>(args[i].c_str()));
        }
        argv.push_back(nullptr);

        const pid_t pid = fork();
        if (pid < 0) {
            close(pipes[0]);
            close(pipes[1]);
            if (hasErrorPipe) {
                close(errorPipe[0]);
                close(errorPipe[1]);
            }
            return -1;
        }

        if (pid == 0) {
            setpgid(0, 0);
            if (hasErrorPipe) close(errorPipe[0]);
            const int nullInput = open("/dev/null", O_RDONLY);
            if (nullInput >= 0) {
                dup2(nullInput, STDIN_FILENO);
                if (nullInput > STDERR_FILENO) close(nullInput);
            }
            dup2(pipes[1], STDOUT_FILENO);
            dup2(pipes[1], STDERR_FILENO);
            close(pipes[0]);
            close(pipes[1]);

            execvp(argv[0], argv.data());

            if (hasErrorPipe) {
                const int savedErrno = errno;
                (void)write(errorPipe[1], &savedErrno, sizeof(savedErrno));
            }
            _exit(127);
        }

        close(pipes[1]);
        setpgid(pid, pid);

        if (hasErrorPipe) {
            close(errorPipe[1]);
            int childError = 0;
            ssize_t readBytes = -1;
            do {
                readBytes = read(errorPipe[0], &childError, sizeof(childError));
            } while (readBytes < 0 && errno == EINTR);
            close(errorPipe[0]);
            if (readBytes == static_cast<ssize_t>(sizeof(childError))) {
                int ignored = 0;
                while (waitpid(pid, &ignored, 0) < 0 && errno == EINTR) {}
                close(pipes[0]);
                return -1;
            }
        }

        const int currentFlags = fcntl(pipes[0], F_GETFL, 0);
        if (currentFlags >= 0) fcntl(pipes[0], F_SETFL, currentFlags | O_NONBLOCK);

        std::string pending;
        bool exited = false;
        bool eof = false;
        bool cancelled = false;
        bool terminateSent = false;
        bool killSent = false;
        int status = 0;
        auto cancelStarted = std::chrono::steady_clock::time_point{};

        for (;;) {
            const bool taskCancelled = taskId >= 0 &&
                TaskManager::getInstance().isCancellationRequested(taskId);
            const bool ownerCancelled = shouldCancel && shouldCancel();
            if (!terminateSent && (taskCancelled || ownerCancelled)) {
                cancelled = true;
                terminateSent = true;
                cancelStarted = std::chrono::steady_clock::now();
                kill(-pid, SIGTERM);
                kill(pid, SIGTERM);
            }
            if (cancelled && !killSent &&
                std::chrono::steady_clock::now() - cancelStarted > std::chrono::seconds(2)) {
                kill(-pid, SIGKILL);
                kill(pid, SIGKILL);
                killSent = true;
            }

            struct pollfd descriptor{};
            descriptor.fd = pipes[0];
            descriptor.events = POLLIN;
            const int pollResult = poll(&descriptor, 1, 30);
            if (pollResult > 0 && (descriptor.revents & (POLLIN | POLLHUP | POLLERR))) {
                DrainAvailable(pipes[0], pending, eof, onLine);
            }

            if (!exited) {
                const pid_t waitResult = waitpid(pid, &status, WNOHANG);
                if (waitResult == pid) {
                    exited = true;
                } else if (waitResult < 0 && errno != EINTR) {
                    exited = true;
                    status = 0;
                }
            }

            if (exited) {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
                for (;;) {
                    DrainAvailable(pipes[0], pending, eof, onLine);
                    if (eof || std::chrono::steady_clock::now() >= deadline) break;
                    struct pollfd tail{};
                    tail.fd = pipes[0];
                    tail.events = POLLIN;
                    poll(&tail, 1, 20);
                }
                break;
            }
        }

        close(pipes[0]);
        if (!pending.empty() && onLine) onLine(pending);

        if (cancelled) return -2;
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
        return 1;
#endif
    }
}
