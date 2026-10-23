#include "UI/AppUI.h"
#include "UI/Theme.h"
#include "Core/Settings.h"
#include "Core/TaskManager.h"
#include "Core/TrayIcon.h"
#include "Modules/Downloader.h"
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <iostream>
#include <windows.h>

int main() {
    // Use the executable directory as the working directory (also works with Unicode paths).
    wchar_t exePath[MAX_PATH] = {};
    const DWORD exeLength = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (exeLength > 0 && exeLength < MAX_PATH) {
        for (DWORD i = exeLength; i > 0; --i) {
            if (exePath[i - 1] == L'\\' || exePath[i - 1] == L'/') {
                exePath[i - 1] = L'\0';
                break;
            }
        }
        if (exePath[0] != L'\0') SetCurrentDirectoryW(exePath);
    }

    Settings& settings = Settings::getInstance();
    settings.load();
    TaskManager::getInstance(); // Initialize the worker pool after loading the saved concurrency setting.

    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "All In One Tool by A3V", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // VSync keeps idle GPU usage low.

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    if (settings.darkMode) Theme::ApplyModernDarkStyle();
    else Theme::ApplyModernLightStyle();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    TrayIcon::Initialize(glfwGetWin32Window(window), settings.minimizeToTray, [window] {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    });
    Downloader::RefreshToolStatusAsync(settings.checkForUpdatesOnStartup);

    while (!glfwWindowShouldClose(window)) {
        // Wait while idle, but wake periodically to refresh task progress.
        glfwWaitEventsTimeout(0.20);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        AppUI::RenderMainWindow();

        ImGui::Render();
        int display_w = 0, display_h = 0;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    Downloader::RequestShutdown();
    TaskManager::getInstance().cancelAll();
    Downloader::WaitForToolStatusRefresh();
    TrayIcon::Shutdown();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
