cmake_minimum_required(VERSION 3.20)
project(AllInOneTool VERSION 1.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(ALLINONE_USE_SYSTEM_GLFW "Use a system GLFW instead of the bundled copy" OFF)
option(ALLINONE_ENABLE_LTO "Enable link-time optimization" ON)

find_package(Threads REQUIRED)

set(GLFW_TARGET "")
if(ALLINONE_USE_SYSTEM_GLFW)
    find_package(glfw3 REQUIRED)
    if(TARGET glfw)
        set(GLFW_TARGET glfw)
    elseif(TARGET glfw3)
        set(GLFW_TARGET glfw3)
    else()
        message(FATAL_ERROR "glfw3 was found but no usable CMake target is available")
    endif()
endif()

if(NOT GLFW_TARGET)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory(external/glfw EXCLUDE_FROM_ALL)
    set(GLFW_TARGET glfw)
endif()

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui/backends
)

set(SOURCES
    src/main.cpp
    src/Core/Platform.cpp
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
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/backends/imgui_impl_glfw.cpp
    external/imgui/backends/imgui_impl_opengl3.cpp
)

add_executable(AllInOneTool ${SOURCES})

if(ALLINONE_ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT ALLINONE_IPO_SUPPORTED OUTPUT ALLINONE_IPO_ERROR LANGUAGES CXX)
    if(ALLINONE_IPO_SUPPORTED)
        set_property(TARGET AllInOneTool PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    else()
        message(STATUS "LTO is not available: ${ALLINONE_IPO_ERROR}")
    endif()
endif()

if(WIN32)
    set_target_properties(AllInOneTool PROPERTIES OUTPUT_NAME "All In One Tool by A3V" WIN32_EXECUTABLE TRUE)
    target_link_libraries(AllInOneTool PRIVATE opengl32 ${GLFW_TARGET} Threads::Threads comdlg32 gdi32 shell32 ole32 uuid)
elseif(APPLE)
    set_target_properties(AllInOneTool PROPERTIES OUTPUT_NAME "all-in-one-tool")
    find_library(COCOA_LIB Cocoa REQUIRED)
    find_library(IOKIT_LIB IOKit REQUIRED)
    find_library(COREVIDEO_LIB CoreVideo REQUIRED)
    find_package(OpenGL REQUIRED)
    target_link_libraries(AllInOneTool PRIVATE OpenGL::GL ${GLFW_TARGET} Threads::Threads ${COCOA_LIB} ${IOKIT_LIB} ${COREVIDEO_LIB})
else()
    set_target_properties(AllInOneTool PROPERTIES OUTPUT_NAME "all-in-one-tool")
    find_package(OpenGL REQUIRED)
    target_link_libraries(AllInOneTool PRIVATE OpenGL::GL ${GLFW_TARGET} Threads::Threads dl)
endif()
