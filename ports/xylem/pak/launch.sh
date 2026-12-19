#!/bin/sh
# SDL Reader launcher for Leaf 1.0 on Xylem (mlp1-xylem, rgdsplus-xylem).
# Preserves Leaf's exported environment; only provides Xylem-safe fallbacks.

set -eu

find_sdcard_root() {
    for d in /mnt/sdcard /mnt/SDCARD /storage /sdcard; do
        [ -d "$d" ] && echo "$d" && return 0
    done
    echo "/mnt/sdcard"
}

SDCARD_ROOT="${SDCARD_PATH:-$(find_sdcard_root)}"

# Source Leaf runtime paths if available, without overriding what Leaf already set
if [ -n "${UMRK_ENV_FILE:-}" ] && [ -f "$UMRK_ENV_FILE" ]; then
    . "$UMRK_ENV_FILE"
elif [ -n "${SDCARD_PATH:-}" ] && [ -n "${PLATFORM:-}" ] && \
     [ -f "$SDCARD_PATH/.system/leaf/platforms/$PLATFORM/launcher/env.sh" ]; then
    . "$SDCARD_PATH/.system/leaf/platforms/$PLATFORM/launcher/env.sh"
elif [ -f "${SDCARD_ROOT}/Apps/env.sh" ]; then
    . "${SDCARD_ROOT}/Apps/env.sh"
fi

SDCARD_ROOT="${SDCARD_PATH:-$SDCARD_ROOT}"

PAK_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PAK_BASENAME=$(basename -- "$PAK_DIR")
PAK_NAME=${PAK_BASENAME%.*}
BIN_DIR="$PAK_DIR/bin"

cd "$PAK_DIR"

# State directory
SHARED_USERDATA_ROOT="${SHARED_USERDATA_PATH:-${USERDATA_PATH:-${HOME:-/tmp}/.userdata}}"
export HOME="$SHARED_USERDATA_ROOT/$PAK_NAME"
mkdir -p "$HOME"

# Logging (never let an unwritable FAT log abort app launch)
LOG_ROOT="${LOGS_PATH:-$SHARED_USERDATA_ROOT/logs}"
if mkdir -p "$LOG_ROOT" 2>/dev/null && ( : >"$LOG_ROOT/$PAK_NAME.txt" ) 2>/dev/null; then
    LOG_FILE="$LOG_ROOT/$PAK_NAME.txt"
    exec >>"$LOG_FILE" 2>&1
fi

echo "=== Launching $PAK_NAME (Xylem) at $(date) ==="
echo "Arguments: $*"
echo "SD card root: $SDCARD_ROOT"

# Wayland / Weston defaults on Xylem (keep Leaf's values when already set)
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/xylem/xdg}"
export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-1}"
if [ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ] || [ -d "$XDG_RUNTIME_DIR" ]; then
    export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-wayland}"
fi

# Browser root: one folder with an entry per card, as stock's /media is. Xylem
# mounts the cards at /mnt/sdcard and /roms, with nothing in common above them,
# so it is made here, in memory. The browser can't go above it. The paths in the
# reading history stay the same whether or not the second card is in.
SECOND_CARD="${UMRK_SECONDARY_SDCARD_PATH:-/roms}"
card_folder() {
    dir=/tmp/sdlreader-cards
    mkdir -p "$dir" 2>/dev/null || return 1
    rm -f "$dir/SD Card 1" "$dir/SD Card 2"
    ln -s "$SDCARD_ROOT" "$dir/SD Card 1" 2>/dev/null || return 1
    if mountpoint -q "$SECOND_CARD" 2>/dev/null; then
        ln -s "$SECOND_CARD" "$dir/SD Card 2" 2>/dev/null || true
    fi
    echo "$dir"
}

export SDL_READER_DEFAULT_DIR="${SDL_READER_DEFAULT_DIR:-$(card_folder || echo "$SDCARD_ROOT")}"
export SDL_READER_STATE_DIR="${SDL_READER_STATE_DIR:-${UMRK_APPS_DATA_PATH:-$HOME}}"

# Only prepend private lib dir if a package actually ships one
if [ -d "$PAK_DIR/lib" ]; then
    if [ -n "${LD_LIBRARY_PATH-}" ]; then
        export LD_LIBRARY_PATH="$PAK_DIR/lib:$LD_LIBRARY_PATH"
    else
        export LD_LIBRARY_PATH="$PAK_DIR/lib"
    fi
fi

READER_BIN="$BIN_DIR/sdl_reader_cli"

if [ ! -x "$READER_BIN" ]; then
    echo "ERROR: Reader binary not found or not executable: $READER_BIN" >&2
    exit 1
fi

echo "=== Starting file browser ==="
exec "$READER_BIN" -b "$@"
