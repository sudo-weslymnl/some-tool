cmake_minimum_required(VERSION 3.20)
project(AllInOneTool VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Options
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)

# Find Packages / Dependencies
find_package(Threads REQUIRED)

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui/backends
    ${CMAKE_CURRENT_SOURCE_DIR}/external/nlohmann
)

# Source files
set(SOURCES
    src/main.cpp
    src/Core/TaskManager.cpp
    src/Core/Settings.cpp
    src/Core/PathUtils.cpp
    src/Core/ProcessUtils.cpp
    src/Core/TrayIcon.cpp
    src/Modules/Downloader.cpp
    src/Modules/MediaConverter.cpp
    src/Modules/PdfConverter.cpp
    src/UI/Theme.cpp
    src/UI/AppUI.cpp
    # Dear ImGui sources
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/backends/imgui_impl_glfw.cpp
    external/imgui/backends/imgui_impl_opengl3.cpp
)

add_executable(AllInOneTool WIN32 ${SOURCES})

# Mengatur agar nama file .exe output menjadi "All In One Tool by A3V"
set_target_properties(AllInOneTool PROPERTIES OUTPUT_NAME "All In One Tool by A3V")

# Platform specific libraries (Menggunakan glfw3 untuk Windows/MSYS2)
if(WIN32)
    target_link_libraries(AllInOneTool PRIVATE opengl32 glfw3 Threads::Threads comdlg32 gdi32 shell32 ole32)
elseif(APPLE)
    find_library(COCOA_LIB Cocoa)
    find_library(IOKIT_LIB IOKit)
    find_library(COREVIDEO_LIB CoreVideo)
    target_link_libraries(AllInOneTool PRIVATE ${COCOA_LIB} ${IOKIT_LIB} ${COREVIDEO_LIB} glfw3 Threads::Threads)
else()
    target_link_libraries(AllInOneTool PRIVATE GL glfw3 dl Threads::Threads)
endif()