#include "Core/TrayIcon.h"
#include "Core/Settings.h"

#include <algorithm>
#include <mutex>
#include <string>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif

#if defined(_WIN32)
namespace TrayIcon {
    namespace {
        constexpr UINT kTrayMessage = WM_APP + 0x4A1;
        constexpr UINT kMenuRestore = 41001;
        constexpr UINT kMenuExit = 41002;

        HWND g_window = nullptr;
        WNDPROC g_previousProc = nullptr;
        bool g_enabled = false;
        bool g_iconAdded = false;
        std::mutex g_iconMutex;
        NOTIFYICONDATAW g_icon{};
        std::function<void()> g_requestExit;

        std::wstring ToWide(const std::string& text) {
            if (text.empty()) return {};
            const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                static_cast<int>(text.size()), nullptr, 0);
            if (count <= 0) return {};
            std::wstring result(static_cast<size_t>(count), L'\0');
            if (MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                result.data(), count) <= 0) return {};
            return result;
        }

        void AddIcon() {
            std::lock_guard<std::mutex> lock(g_iconMutex);
            if (!g_enabled || g_iconAdded || !g_window) return;
            g_icon = {};
            g_icon.cbSize = sizeof(g_icon);
            g_icon.hWnd = g_window;
            g_icon.uID = 1;
            g_icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
            g_icon.uCallbackMessage = kTrayMessage;
            g_icon.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
            lstrcpynW(g_icon.szTip, L"All In One Tool by A3V", ARRAYSIZE(g_icon.szTip));
            g_iconAdded = Shell_NotifyIconW(NIM_ADD, &g_icon) == TRUE;
            if (g_iconAdded) {
                g_icon.uVersion = NOTIFYICON_VERSION_4;
                Shell_NotifyIconW(NIM_SETVERSION, &g_icon);
            }
        }

        void RemoveIcon() {
            std::lock_guard<std::mutex> lock(g_iconMutex);
            if (g_iconAdded) Shell_NotifyIconW(NIM_DELETE, &g_icon);
            g_iconAdded = false;
        }

        void HideToTray() {
            AddIcon();
            ShowWindow(g_window, SW_HIDE);
        }

        void RestoreWindow() {
            RemoveIcon();
            ShowWindow(g_window, SW_RESTORE);
            SetForegroundWindow(g_window);
        }

        void ShowContextMenu() {
            if (!g_window) return;
            POINT point{};
            GetCursorPos(&point);
            HMENU menu = CreatePopupMenu();
            if (!menu) return;
            const bool indonesian = Settings::getInstance().language == "id-ID";
            AppendMenuW(menu, MF_STRING, kMenuRestore,
                indonesian ? L"Buka All In One Tool" : L"Open All In One Tool");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, kMenuExit, indonesian ? L"Keluar" : L"Exit");
            SetForegroundWindow(g_window);
            const UINT command = TrackPopupMenu(menu,
                TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                point.x, point.y, 0, g_window, nullptr);
            DestroyMenu(menu);
            if (command == kMenuRestore) RestoreWindow();
            else if (command == kMenuExit && g_requestExit) g_requestExit();
            PostMessageW(g_window, WM_NULL, 0, 0);
        }

        LRESULT CALLBACK TrayWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
            if (message == WM_CLOSE && g_enabled) {
                HideToTray();
                return 0;
            }
            if (message == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_MINIMIZE && g_enabled) {
                HideToTray();
                return 0;
            }
            if (message == kTrayMessage && g_iconAdded) {
                const UINT event = LOWORD(lParam);
                if (event == WM_LBUTTONUP || event == WM_LBUTTONDBLCLK) RestoreWindow();
                else if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) ShowContextMenu();
                return 0;
            }
            return g_previousProc ? CallWindowProcW(g_previousProc, hwnd, message, wParam, lParam)
                                  : DefWindowProcW(hwnd, message, wParam, lParam);
        }
    }

    bool IsSupported() {
        return true;
    }

    void Initialize(void* nativeWindow, bool enabled, std::function<void()> requestExit) {
        g_window = static_cast<HWND>(nativeWindow);
        g_enabled = enabled;
        g_requestExit = std::move(requestExit);
        if (!g_window) return;
        g_previousProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(TrayWindowProc)));
    }

    void SetEnabled(bool enabled) {
        g_enabled = enabled;
        if (!g_enabled) RemoveIcon();
    }

    void Shutdown() {
        RemoveIcon();
        if (g_window && g_previousProc) {
            SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_previousProc));
        }
        g_window = nullptr;
        g_previousProc = nullptr;
        g_enabled = false;
        g_requestExit = {};
    }

    void ShowNotification(const std::string& title, const std::string& message) {
        std::lock_guard<std::mutex> lock(g_iconMutex);
        if (!g_iconAdded) return;
        const std::wstring wideTitle = ToWide(title);
        const std::wstring wideMessage = ToWide(message);
        g_icon.uFlags = NIF_INFO;
        lstrcpynW(g_icon.szInfoTitle, wideTitle.c_str(), ARRAYSIZE(g_icon.szInfoTitle));
        lstrcpynW(g_icon.szInfo, wideMessage.c_str(), ARRAYSIZE(g_icon.szInfo));
        g_icon.dwInfoFlags = NIIF_INFO;
        g_icon.uTimeout = 5000;
        Shell_NotifyIconW(NIM_MODIFY, &g_icon);
        g_icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    }
}
#else
namespace TrayIcon {
    bool IsSupported() {
        return false;
    }

    void Initialize(void*, bool, std::function<void()>) {}

    void SetEnabled(bool) {}

    void Shutdown() {}

    void ShowNotification(const std::string&, const std::string&) {}
}
#endif
