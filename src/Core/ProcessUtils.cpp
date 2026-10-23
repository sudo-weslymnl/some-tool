#include "Core/ProcessUtils.h"

#include "Core/TaskManager.h"

#include <algorithm>
#include <string>
#include <vector>
#include <windows.h>

namespace Core {
    namespace {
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
    }

    int RunProcessCapture(const std::vector<std::string>& args,
                          const std::function<void(const std::string&)>& onLine,
                          int taskId,
                          const std::function<bool()>& shouldCancel) {
        if (args.empty() || args.front().empty()) return -1;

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
                // Drain anything already buffered, without waiting for a child process to close inherited handles.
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
    }
}
