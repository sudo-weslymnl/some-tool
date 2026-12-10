#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
CACHE_DIR="${CACHE_DIR:-$BUILD_DIR/package-cache}"
APP_BINARY="${APP_BINARY:-$BUILD_DIR/all-in-one-tool}"
VERSION="${VERSION:-1.1.1}"
ARCH="${ARCH:-x86_64}"
VARIANT="${1:-all}"

usage() {
    cat <<EOF
Usage: $(basename "$0") [full|vanilla|all]

  full     Bundle yt-dlp, FFmpeg, Ghostscript, and Poppler with the app.
  vanilla  Bundle only the app; use the tools installed on the system.
  all      Build both variants (default).
EOF
}

case "$VARIANT" in
    full|vanilla|all) ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 1 ;;
esac

if [[ "${SKIP_BUILD:-0}" != "1" ]]; then
    cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build "$BUILD_DIR"
fi

if [[ ! -x "$APP_BINARY" ]]; then
    echo "Application binary was not found: $APP_BINARY" >&2
    exit 1
fi

mkdir -p "$CACHE_DIR" "$DIST_DIR"

download() {
    local url="$1"
    local output="$2"
    if [[ ! -s "$output" ]]; then
        curl -fL --http1.1 --retry 5 --retry-all-errors --retry-delay 2 \
            -o "$output.part" "$url"
        mv -f "$output.part" "$output"
    fi
}

fetch_bundled_tools() {
    if [[ ! -x "$CACHE_DIR/yt-dlp" ]]; then
        download "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_linux" \
            "$CACHE_DIR/yt-dlp.download"
        chmod +x "$CACHE_DIR/yt-dlp.download"
        "$CACHE_DIR/yt-dlp.download" --version >/dev/null
        mv -f "$CACHE_DIR/yt-dlp.download" "$CACHE_DIR/yt-dlp"
    fi

    if [[ ! -x "$CACHE_DIR/ffmpeg" || ! -x "$CACHE_DIR/ffprobe" ]]; then
        local archive="$CACHE_DIR/ffmpeg.tar.xz"
        download "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-linux64-gpl.tar.xz" \
            "$archive"
        rm -rf "$CACHE_DIR/ffmpeg-extract"
        mkdir -p "$CACHE_DIR/ffmpeg-extract"
        tar -xJf "$archive" -C "$CACHE_DIR/ffmpeg-extract"
        local ffmpeg_path ffprobe_path
        ffmpeg_path="$(find "$CACHE_DIR/ffmpeg-extract" -type f -name ffmpeg | head -n 1)"
        ffprobe_path="$(find "$CACHE_DIR/ffmpeg-extract" -type f -name ffprobe | head -n 1)"
        if [[ -z "$ffmpeg_path" || -z "$ffprobe_path" ]]; then
            echo "FFmpeg or ffprobe was not found in the archive" >&2
            exit 1
        fi
        cp -f "$ffmpeg_path" "$CACHE_DIR/ffmpeg"
        cp -f "$ffprobe_path" "$CACHE_DIR/ffprobe"
        chmod +x "$CACHE_DIR/ffmpeg" "$CACHE_DIR/ffprobe"
        strip --strip-all "$CACHE_DIR/ffmpeg" "$CACHE_DIR/ffprobe" 2>/dev/null || true
        rm -rf "$CACHE_DIR/ffmpeg-extract" "$archive"
    fi
}

copy_libraries() {
    local output="$1"
    shift
    local executable library name
    for executable in "$@"; do
        ldd "$executable" | awk '/=> \// {print $3} /^\// {print $1}'
    done | sort -u | while IFS= read -r library; do
        [[ -f "$library" ]] || continue
        name="$(basename "$library")"
        case "$name" in
            libc.so.*|libm.so.*|libpthread.so.*|libdl.so.*|librt.so.*|libresolv.so.*|ld-linux*|linux-vdso*) continue ;;
            libGL.so.*|libGLX.so.*|libOpenGL.so.*|libEGL.so.*|libGLdispatch.so.*|libvulkan.so.*|libdrm.so.*) continue ;;
        esac
        cp -Lf "$library" "$output/$name"
    done
}

write_launcher() {
    local appdir="$1"
    local variant="$2"

    if [[ "$variant" == "full" ]]; then
        cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
set -e
HERE="${APPDIR:-$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)}"
GS_ROOT="$HERE/usr/share/ghostscript"
export PATH="$HERE/usr/bin:$PATH"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export GS_LIB="$GS_ROOT/Resource/Init:$GS_ROOT/lib:$GS_ROOT/Resource/Font:$GS_ROOT/fonts"
export GS_FONTPATH="$HERE/usr/share/fonts/gsfonts:$GS_ROOT/fonts"
export POPPLER_DATADIR="$HERE/usr/share/poppler"
export ALLINONE_DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/all-in-one-tool"
exec "$HERE/usr/bin/all-in-one-tool" "$@"
EOF
    else
        cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
set -e
HERE="${APPDIR:-$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)}"
export ALLINONE_DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/all-in-one-tool"
exec "$HERE/usr/bin/all-in-one-tool" "$@"
EOF
    fi
    chmod +x "$appdir/AppRun"
}

write_desktop_files() {
    local appdir="$1"

    cat > "$appdir/all-in-one-tool.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=All In One Tool
Comment=Downloads, media conversion, and PDF tools
Exec=all-in-one-tool
Icon=all-in-one-tool
Terminal=false
Categories=Utility;
EOF

    if command -v magick >/dev/null 2>&1; then
        magick -size 256x256 xc:'#0b1220' -fill '#1f6feb' \
            -draw 'roundrectangle 12,12 244,244 48,48' -fill white \
            -font /usr/share/fonts/TTF/DejaVuSans-Bold.ttf -pointsize 88 \
            -gravity center -annotate +0+2 'A3V' "$appdir/all-in-one-tool.png"
    else
        ffmpeg -hide_banner -loglevel error -f lavfi -i "color=c=0x1f6feb:s=256x256" \
            -frames:v 1 -update 1 "$appdir/all-in-one-tool.png"
    fi
    mkdir -p "$appdir/usr/share/icons/hicolor/256x256/apps"
    cp -f "$appdir/all-in-one-tool.png" \
        "$appdir/usr/share/icons/hicolor/256x256/apps/all-in-one-tool.png"
    ln -sf all-in-one-tool.png "$appdir/.DirIcon"
}

resolve_appimagetool() {
    if [[ -n "${APPIMAGETOOL:-}" ]]; then
        echo "$APPIMAGETOOL"
        return
    fi
    if command -v appimagetool >/dev/null 2>&1; then
        command -v appimagetool
        return
    fi
    local cache="$CACHE_DIR/appimage-tool"
    mkdir -p "$cache"
    download "https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage" \
        "$cache/appimagetool.AppImage"
    chmod +x "$cache/appimagetool.AppImage"
    if [[ ! -x "$cache/squashfs-root/AppRun" ]]; then
        (cd "$cache" && ./appimagetool.AppImage --appimage-extract >/dev/null)
    fi
    echo "$cache/squashfs-root/AppRun"
}

package_variant() {
    local variant="$1"
    local appdir="$BUILD_DIR/appimage/AllInOneTool-$variant.AppDir"
    local suffix=""
    if [[ "$variant" == "vanilla" ]]; then
        suffix="-vanilla"
    fi

    echo "==> Packaging $variant variant"
    rm -rf "$appdir"
    mkdir -p "$appdir/usr/bin" "$appdir/usr/lib" "$appdir/usr/share"

    cp -f "$APP_BINARY" "$appdir/usr/bin/all-in-one-tool"

    if [[ "$variant" == "full" ]]; then
        fetch_bundled_tools

        cp -f "$CACHE_DIR/yt-dlp" "$appdir/usr/bin/yt-dlp"
        cp -f "$CACHE_DIR/ffmpeg" "$appdir/usr/bin/ffmpeg"
        cp -f "$CACHE_DIR/ffprobe" "$appdir/usr/bin/ffprobe"

        local tool
        for tool in pdfimages pdfunite pdftotext pdfinfo pdfseparate pdftoppm; do
            cp -Lf "$(command -v "$tool")" "$appdir/usr/bin/$tool"
        done
        cp -Lf "$(command -v gs)" "$appdir/usr/bin/gs"

        cp -a /usr/share/ghostscript/. "$appdir/usr/share/ghostscript/"
        cp -a /usr/share/poppler/. "$appdir/usr/share/poppler/"
        if [[ -d /usr/share/fonts/gsfonts ]]; then
            mkdir -p "$appdir/usr/share/fonts"
            cp -a /usr/share/fonts/gsfonts "$appdir/usr/share/fonts/"
        fi

        copy_libraries "$appdir/usr/lib" "$appdir/usr/bin/gs" "$appdir"/usr/bin/pdf*
    fi

    write_launcher "$appdir" "$variant"
    write_desktop_files "$appdir"

    local appimage_out="$DIST_DIR/AllInOneTool-$VERSION$suffix-$ARCH.AppImage"
    local tarball_out="$DIST_DIR/AllInOneTool-$VERSION$suffix-linux-$ARCH.tar.xz"

    ARCH="$ARCH" "$(resolve_appimagetool)" "$appdir" "$appimage_out" \
        --runtime-file "$RUNTIME_FILE" --no-appstream --comp xz
    tar -cJf "$tarball_out" -C "$appdir" .

    echo "Created:"
    echo "  $appimage_out"
    echo "  $tarball_out"
    echo
}

RUNTIME_FILE="${RUNTIME_FILE:-$CACHE_DIR/runtime-$ARCH}"
download "https://github.com/AppImage/AppImageKit/releases/download/continuous/runtime-$ARCH" \
    "$RUNTIME_FILE"
chmod +x "$RUNTIME_FILE"

if [[ "$VARIANT" == "all" ]]; then
    package_variant full
    package_variant vanilla
else
    package_variant "$VARIANT"
fi
