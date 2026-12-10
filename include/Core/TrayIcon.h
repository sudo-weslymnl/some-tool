#pragma once

#include <functional>
#include <string>

namespace TrayIcon {
    bool IsSupported();
    void Initialize(void* nativeWindow, bool enabled, std::function<void()> requestExit);
    void SetEnabled(bool enabled);
    void Shutdown();
    void ShowNotification(const std::string& title, const std::string& message);
}
