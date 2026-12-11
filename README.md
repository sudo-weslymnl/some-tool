# All In One Tool by A3V

![All In One Tool running on Linux](docs/screenshot.png)

New update after a long time.

One desktop app for grabbing media from the web, converting it with FFmpeg, and working with PDFs. Written in C++20 with Dear ImGui, GLFW and OpenGL. Runs on Linux and Windows.

## What it does

- Downloads video or audio with yt-dlp, including batch lists and YouTube search
- Converts media through FFmpeg, with format, resolution, and speed presets
- Compresses, merges, splits and renders PDFs, and pulls out text or images
- Keeps everything in a task queue with logs, cancel and retry
- Checks whether the external tools it needs are actually installed

TikTok Downloader is disabled for now.

## Install

Grab an AppImage or the Windows `.exe` from the [releases page](https://github.com/sudo-weslymnl/some-tool/releases). There are two Linux builds: `full` ships every external tool inside the package, `vanilla` uses what you already have installed. Both keep settings and downloads in `~/.local/share/all-in-one-tool`.

## Build

### Linux

```bash
sudo pacman -S --needed cmake ninja gcc pkgconf mesa \
    libx11 libxrandr libxinerama libxcursor libxi wayland wayland-protocols

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/all-in-one-tool
```

GLFW is vendored in `external/glfw`, so there is no system GLFW package to install. Link-time optimization is on by default; pass `-DALLINONE_ENABLE_LTO=OFF` if your toolchain does not support it.

### Windows

Install MSYS2 UCRT64 with GCC, CMake, Ninja and the OpenGL headers, then run the same two CMake commands. The result is `build/All In One Tool by A3V.exe`.

You can also cross-compile from Linux with clang, lld and a MinGW-w64 sysroot:

```bash
MINGW_SYSROOT=/path/to/mingw64 \
cmake -S . -B build-windows -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-clang.cmake \
    -DCMAKE_BUILD_TYPE=Release
cmake --build build-windows
```

The Windows executable only imports system DLLs, so it does not need a MinGW runtime next to it. To test it on Linux, `scripts/run-windows-proton.sh` runs it through Proton and keeps the prefix in `build-windows/proton-prefix`.

## Packaging

`scripts/package-linux.sh` builds the AppImage and portable archive. With no argument it builds both variants:

```bash
./scripts/package-linux.sh          # full + vanilla
./scripts/package-linux.sh full     # bundles yt-dlp, FFmpeg, Ghostscript, Poppler
./scripts/package-linux.sh vanilla  # uses the tools installed on the system
```

The full build downloads yt-dlp and FFmpeg once into `build/package-cache`, so the machine you package on needs network access. Output lands in `dist/`.

## Settings

Settings are written to `settings.ini`. A portable build keeps the file next to the executable; a system-wide install falls back to `~/.local/share/all-in-one-tool`. Back it up before moving the app to another folder.

## Notes

- External tools are started with argument vectors, not shell strings, so paths with spaces and Unicode work.
- Cancel kills the whole process group: `SIGTERM` first, then `SIGKILL` after two seconds on Linux.
- Pause and resume are not implemented. Use Cancel and Retry.
- The tray icon only exists on Windows.
- PDF features need Ghostscript and Poppler. On Linux the app shows the `pacman` command in Settings if they are missing.

About macOS, i will make it later but only the x86-64 not arm.
