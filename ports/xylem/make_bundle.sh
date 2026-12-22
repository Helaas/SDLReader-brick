#!/usr/bin/env bash
# Binary verification, library filtering, and stripping for Xylem packages.
#
# How this script decides what NOT to bundle:
#   1. Reads ELF DT_NEEDED entries via $READELF -d (cross-safe; never runs ldd).
#   2. Every library in $SYSROOT/lib or $SYSROOT/usr/lib comes from Xylem's
#      matching Buildroot 2026.02.3 SDK and is already in Xylem's base rootfs
#      (glibc, libstdc++, libgcc_s, SDL2, SDL2_ttf, freetype, harfbuzz, zlib,
#      Wayland, etc.) EXCEPT the PortMaster-floor-only set listed in
#      xylem-toolchain's README (which ships only on PORTMASTER=1 images).
#   3. Any DT_NEEDED in the PortMaster-floor-only set fails the build so
#      SDLReader never accidentally links a non-base .so (such as libzstd.so.1).
#   4. Any DT_NEEDED present in Xylem's base sysroot is skipped (not bundled).
#   5. Only a DT_NEEDED absent from Xylem's sysroot would be bundled from
#      EXTRA_LIB_DIRS (if set); otherwise an unresolved NEEDED fails the build.
set -Eeuo pipefail
trap 'echo "ERROR at line $LINENO" >&2; exit 1' ERR

TOOLCHAIN_DIR="${TOOLCHAIN_DIR:-/opt/xylem-toolchain}"
CROSS_TRIPLE="${CROSS_TRIPLE:-aarch64-buildroot-linux-gnu}"
CROSS_COMPILE="${CROSS_COMPILE:-${CROSS_TRIPLE}-}"
SYSROOT="${SYSROOT:-${TOOLCHAIN_DIR}/${CROSS_TRIPLE}/sysroot}"
READELF="${READELF:-${CROSS_COMPILE}readelf}"
STRIP="${STRIP:-${CROSS_COMPILE}strip}"

BIN="${BIN:-./build/mlp1-xylem/sdl_reader_cli}"
DEST="${DEST:-./bundle}"

if [[ "$DEST" == */lib ]]; then
    BINDIR="$(dirname "$DEST")/bin"
    LIBDIR="$DEST"
else
    BINDIR="$DEST/bin"
    LIBDIR="$DEST/lib"
fi

# Libraries present in xylem-toolchain's sysroot only for PORTMASTER=1 images
# (see xylem-toolchain README). Standalone Leaf paks must not dynamically link them.
PORTMASTER_ONLY_REGEX='^(libSDL2_gfx|libSDL2_mixer|libSDL2_net|libopenal|libogg|libvorbis|libopus|libmpg123|libzstd|libgomp)([-.]|$)'

[ -f "$BIN" ] || { echo "Missing binary: $BIN" >&2; exit 1; }
[ -d "$SYSROOT" ] || { echo "Missing sysroot: $SYSROOT" >&2; exit 1; }

VERIFY_SCRIPT="${TOOLCHAIN_DIR}/share/xylem-toolchain/verify-binary.sh"
if [ -f "$VERIFY_SCRIPT" ]; then
    SYSROOT="$SYSROOT" READELF="$READELF" sh "$VERIFY_SCRIPT" "$BIN"
fi

mkdir -p "$BINDIR"
BIN_NAME="$(basename "$BIN")"
cp -f "$BIN" "$BINDIR/$BIN_NAME"
chmod +x "$BINDIR/$BIN_NAME"

in_xylem_base_root() {
    local soname="$1"
    [ -e "$SYSROOT/lib/$soname" ] || [ -e "$SYSROOT/usr/lib/$soname" ]
}

needed_libs="$("$READELF" -d "$BIN" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort -u)"

bundled=0
while IFS= read -r soname; do
    [ -n "$soname" ] || continue

    if printf '%s\n' "$soname" | grep -Eq "$PORTMASTER_ONLY_REGEX"; then
        echo "ERROR: $BIN dynamically links PortMaster-floor-only library $soname; link it statically." >&2
        exit 1
    fi

    if in_xylem_base_root "$soname"; then
        echo "Skip (provided by Xylem rootfs): $soname"
        continue
    fi

    found=""
    if [ -n "${EXTRA_LIB_DIRS:-}" ]; then
        IFS=':' read -r -a extra_dirs <<< "$EXTRA_LIB_DIRS"
        for dir in "${extra_dirs[@]}"; do
            if [ -e "$dir/$soname" ]; then
                found="$dir/$soname"
                break
            fi
        done
    fi

    if [ -z "$found" ]; then
        echo "ERROR: $BIN requires $soname, which is not in Xylem's base sysroot ($SYSROOT)." >&2
        exit 1
    fi

    mkdir -p "$LIBDIR"
    cp -aL "$found" "$LIBDIR/$soname"
    echo "Bundled (non-system): $soname"
    bundled=$((bundled + 1))
done <<< "$needed_libs"

"$STRIP" "$BINDIR/$BIN_NAME"
if [ "$bundled" -gt 0 ]; then
    "$STRIP" --strip-unneeded "$LIBDIR"/*.so* 2>/dev/null || true
elif [ -d "$LIBDIR" ]; then
    rmdir "$LIBDIR" 2>/dev/null || true
fi

echo "Xylem bundle ready: $DEST ($bundled bundled shared libraries)"
