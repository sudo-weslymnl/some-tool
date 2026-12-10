#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EXE="${EXE:-$ROOT/build-windows/All In One Tool by A3V.exe}"
PREFIX="${PREFIX:-$ROOT/build-windows/proton-prefix}"

if [[ ! -f "$EXE" ]]; then
    echo "Windows executable was not found: $EXE" >&2
    exit 1
fi

find_proton() {
    local base candidates
    for base in \
        "$HOME/.local/share/Steam/steamapps/common" \
        "$HOME/.steam/steam/steamapps/common" \
        "$HOME/.steam/root/steamapps/common" \
        "$HOME/.local/share/Steam/compatibilitytools.d" \
        "$HOME/.steam/root/compatibilitytools.d"
    do
        [[ -d "$base" ]] || continue
        candidates=$(find "$base" -maxdepth 2 -type f -name proton -path '*/Proton*/*' 2>/dev/null || true)
        if [[ -n "$candidates" ]]; then
            echo "$candidates" | sort | tail -n 1 | sed 's#/proton$##'
            return 0
        fi
    done
    return 1
}

PROTON_DIR="${PROTON:-}"
if [[ -z "$PROTON_DIR" ]]; then
    PROTON_DIR="$(find_proton || true)"
fi
if [[ -z "$PROTON_DIR" || ! -x "$PROTON_DIR/proton" ]]; then
    echo "Proton was not found. Set PROTON to the Proton directory, for example:" >&2
    echo "  PROTON=\"\$HOME/.local/share/Steam/steamapps/common/Proton - Experimental\" $0" >&2
    exit 1
fi

export STEAM_COMPAT_DATA_PATH="$PREFIX"
export STEAM_COMPAT_CLIENT_INSTALL_PATH="${STEAM_COMPAT_CLIENT_INSTALL_PATH:-$HOME/.local/share/Steam}"
export STEAM_COMPAT_INSTALL_PATH="$ROOT"
mkdir -p "$PREFIX"

echo "Proton:  $PROTON_DIR"
echo "Prefix:  $PREFIX"
echo "Running: $EXE"

exec "$PROTON_DIR/proton" run "$EXE" "$@"
