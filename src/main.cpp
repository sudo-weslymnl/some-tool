#include "UI/AppUI.h"
#include "UI/Theme.h"
#include "Core/Platform.h"
#include "Core/Settings.h"
#include "Core/TaskManager.h"
#include "Core/TrayIcon.h"
#include "Modules/Downloader.h"

#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <iostream>

int main() {
    Core::UseExecutableDirectoryAsWorkingDirectory();

    Settings& settings = Settings::getInstance();
    settings.load();
    TaskManager::getInstance();

    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "all-in-one-tool");
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "all-in-one-tool");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "all-in-one-tool");

    GLFWwindow* window = glfwCreateWindow(1280, 720, "All In One Tool by A3V", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    if (settings.darkMode) Theme::ApplyModernDarkStyle();
    else Theme::ApplyModernLightStyle();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

#if defined(_WIN32)
    TrayIcon::Initialize(glfwGetWin32Window(window), settings.minimizeToTray, [window] {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    });
#else
    TrayIcon::Initialize(window, settings.minimizeToTray && TrayIcon::IsSupported(), [window] {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    });
#endif
    Downloader::RefreshToolStatusAsync(settings.checkForUpdatesOnStartup);

    while (!glfwWindowShouldClose(window)) {
        glfwWaitEventsTimeout(0.20);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        AppUI::RenderMainWindow();

        ImGui::Render();
        int displayWidth = 0;
        int displayHeight = 0;
        glfwGetFramebufferSize(window, &displayWidth, &displayHeight);
        glViewport(0, 0, displayWidth, displayHeight);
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
