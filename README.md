# All In One Tool by A3V

New update after a long time.

Native C++ desktop app built with C++20, Dear ImGui, GLFW, OpenGL, yt-dlp, FFmpeg, Ghostscript, and Poppler. It runs on Windows and Linux.

## Features

- YouTube download and audio extraction through `yt-dlp`.
- Search YouTube for music and enqueue selected results.
- Batch download from a list of URLs or `Artist - Title` queries, with duplicate suppression and a 200-item limit per action.
- FFmpeg conversion for common video/audio formats, batch conversion, resolution options, and encoder speed presets.
- PDF compression presets, merge, split, text/image extraction, metadata inspection, and page rendering.
- Queue/history with progress information, latest output logs, cancellation, retry, status filters, history cleanup, and collision-safe output names for concurrent batch conversions.
- Settings persisted to `settings.ini` beside the executable.
- Optional dark/light theme, task concurrency setting, configurable output folder, tray minimize on Windows, and tray notifications for finished tasks while hidden.
- Dependency status checks for yt-dlp, FFmpeg, Ghostscript, and Poppler tools.

TikTok Downloader is intentionally disabled.

## Dependencies

### Linux (Arch / CachyOS)

```bash
sudo pacman -S --needed cmake ninja gcc clang pkgconf mesa \
    libx11 libxrandr libxinerama libxcursor libxi wayland wayland-protocols \
    yt-dlp ffmpeg ghostscript poppler zenity
```

`kdialog` can be used instead of `zenity` for file dialogs. GLFW is bundled in `external/glfw`, so no system GLFW package is required.

### Windows

Install MSYS2 UCRT64 with GCC, CMake, Ninja, and the OpenGL headers, or use a MinGW-w64 toolchain of your choice. GLFW is bundled.

## Build

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/all-in-one-tool
```

### Windows (MSYS2 UCRT64)

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The executable is `build/All In One Tool by A3V.exe`.

### Linux packages

The packaging script builds two variants:

- **Full** bundles yt-dlp, FFmpeg, FFprobe, Ghostscript, Poppler, the required shared libraries, and the Ghostscript/Poppler data files. The target machine does not need to install any of them.
- **Vanilla** bundles only the application and uses yt-dlp, FFmpeg, Ghostscript, and Poppler from the system.

```bash
./scripts/package-linux.sh all       # both variants
./scripts/package-linux.sh full      # bundled dependencies
./scripts/package-linux.sh vanilla   # system dependencies
```

The script produces:

- `dist/AllInOneTool-1.1.0-x86_64.AppImage` and `dist/AllInOneTool-1.1.0-linux-x86_64.tar.xz` — full variant.
- `dist/AllInOneTool-1.1.0-vanilla-x86_64.AppImage` and `dist/AllInOneTool-1.1.0-vanilla-linux-x86_64.tar.xz` — vanilla variant.

The full variant is the right choice when the target machine has no yt-dlp, FFmpeg, Ghostscript, or Poppler installed. The vanilla variant is smaller and is meant for systems where those packages are already available:

```bash
sudo pacman -S --needed yt-dlp ffmpeg ghostscript poppler zenity
```

Both variants store settings, downloads, and tool updates in `~/.local/share/all-in-one-tool`. If FUSE or AppImageLauncher interferes, run them with:

```bash
APPIMAGE_EXTRACT_AND_RUN=1 ./dist/AllInOneTool-1.1.0-x86_64.AppImage
```

Packaging the full variant requires `yt-dlp`, FFmpeg, Ghostscript, and Poppler on the build machine, plus network access for the yt-dlp and FFmpeg downloads.

### Cross-compiling the Windows executable from Linux

The repository ships `cmake/toolchain-mingw-clang.cmake`. It uses clang with lld and a MinGW-w64 sysroot. Set `MINGW_SYSROOT` to a directory containing the MinGW `include` and `lib` folders:

```bash
MINGW_SYSROOT=/path/to/mingw64 \
cmake -S . -B build-windows -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-clang.cmake \
    -DCMAKE_BUILD_TYPE=Release
cmake --build build-windows
```

The result is `build-windows/All In One Tool by A3V.exe`.

### Running the Windows build on Linux with Proton

Proton is a Wine-based runtime, not a compiler, so it cannot build the executable. It can run the cross-compiled one for testing:

```bash
./scripts/run-windows-proton.sh
```

The script detects Proton under the Steam directories and creates the prefix at `build-windows/proton-prefix`. Set `PROTON` to a specific Proton directory or `EXE` to another executable if needed. `build-windows` is ignored by Git.

## External tools

- The full Linux package includes yt-dlp, FFmpeg, FFprobe, Ghostscript, Poppler, and their supporting files, so nothing has to be installed on the target machine.
- The vanilla Linux package and a plain Linux build use `yt-dlp`, `ffmpeg`, and `ffprobe` from `PATH` or from the application folder. On Windows the names keep the `.exe` suffix.
- Ghostscript is required for PDF compression. Windows uses `gswin64c.exe` / `gswin32c.exe`; Linux uses `gs`.
- Poppler tools such as `pdfimages`, `pdfunite`, `pdftotext`, `pdfinfo`, `pdfseparate`, and `pdftoppm` are required for the PDF features.
- On Linux, PDF dependencies can come from the system package manager or from the all-in-one package. The app shows the matching command in Settings > PDF Dependencies.
- The built-in updater downloads portable yt-dlp and FFmpeg binaries into the application folder on both platforms. On Windows it can also download the Poppler package and the official Ghostscript installer.

## Settings

`settings.ini` is written beside the executable, and the working directory is switched there on startup. Back it up before moving or upgrading the app if you want to keep preferences.

## Notes

- yt-dlp progress can show a percentage and the latest speed/ETA/size line when the source reports it; hover over a progress bar for details.
- External tools are started with argument vectors instead of composed shell strings, so paths with spaces and Unicode characters work.
- Cancel terminates the process group started for the task (`SIGTERM`, then `SIGKILL` after a grace period on Linux; job termination on Windows).
- Pause/resume of a running external process is not included in this build. Use Cancel and Retry.
- Music-search and tool-status subprocesses are asked to stop when the app exits.
- The system tray integration is available on Windows only.

About macOS, i will make it later but only the x86-64 not arm.
