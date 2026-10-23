# All In One Tool by A3V

NATIVE C++ DESKTOP APP

A Windows desktop utility built with C++20, Dear ImGui, GLFW, OpenGL, yt-dlp, FFmpeg, Ghostscript, and Poppler tools.

## Features

- YouTube download and audio extraction through `yt-dlp.exe`.
- Search YouTube for music and enqueue selected results.
- Batch download from a list of URLs or `Artist - Title` queries, with duplicate suppression and a 200-item limit per action.
- FFmpeg conversion for common video/audio formats, batch conversion, resolution options, and encoder speed presets.
- PDF compression presets and batch image extraction.
- Queue/history with progress information, latest output logs, cancellation, retry, status filters, history cleanup, and collision-safe output names for concurrent batch conversions.
- Settings persisted to `settings.ini` beside the executable.
- Optional dark/light theme, task concurrency setting, configurable output folder, tray minimize, and tray notifications for finished tasks while hidden.
- Dependency status checks for yt-dlp, FFmpeg, Ghostscript, and Poppler `pdfimages`.

**TikTok Downloader intentionally remains disabled/in development.** It is not implemented as an active feature in this build.

## Build (MSYS2 UCRT64)

Install the UCRT64 packages for GCC, CMake, GLFW, and OpenGL needed by the project. From the project root:

```bash
cmake -S . -B build
cmake --build build
```

The generated executable is `build/All In One Tool by A3V.exe`.

## External tools

- Place `yt-dlp.exe` and `ffmpeg.exe` (plus `ffprobe.exe`) next to the application, or ensure they can be found by `PATH`.
- Ghostscript's console executable (`gswin64c.exe` or `gswin32c.exe`) is required for PDF compression.
- Poppler's `pdfimages.exe` is required for extracting embedded PDF images.
- The built-in updater retrieves yt-dlp and FFmpeg binaries from their respective online release locations. Only use updates over a trusted network.

## Settings

The application writes `settings.ini` in its working directory (set to the executable's directory on startup). Back up this file before moving or upgrading the app if you want to preserve preferences.

## Notes

- yt-dlp download progress can show percentage and the latest speed/ETA/size line when the source reports it; hover over a progress bar to inspect the details.
- Converter processes use argument-based process creation rather than composing shell command strings, improving support for paths containing spaces and Unicode characters.
- Cancel for external processes terminates the process started for the task. If an external tool spawns a detached child process, the child may require separate cleanup.
- Pause/resume for an already-running external process is not included in this build. Safely pausing arbitrary process trees requires more than suspending a single thread; use Cancel/Retry until a process-tree-safe implementation is available.
- Music-search and tool-status subprocesses are asked to stop when the app exits so the UI does not intentionally leave those operations running in the background.
