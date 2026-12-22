#!/usr/bin/env bash
# Verify the Leaf release metadata agrees with the release version across all
# Leaf platforms (mlp1, mlp1-xylem, rgdsplus-xylem).
#
# The version is carried in three places and a v2.5.1 release shipped with a
# stale 2.4.0 in two of them, which the Pak Rat catalog gate in leaf-docs
# rejects (it requires the artifact's pak_version to equal the catalogued
# version). This check turns that silent drift into a build failure.
#
#   pak.json                    .version              - source of truth, becomes the tag
#   pakrat.json                 .leaf.packages[]      - Pak Rat metadata for all Leaf lanes
#   <built pak>/pak.json        .pak_version/.platform - stamped by write-pak-json.sh
#
# Usage: check-leaf-release.sh [built SDLReader.pak directory] [expected platform]
set -Eeuo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
EXPLICIT_PAK_DIR="${1:-}"
EXPLICIT_PLATFORM="${2:-}"

command -v jq >/dev/null 2>&1 || { echo "Error: check-leaf-release.sh requires jq." >&2; exit 1; }

fail() { echo "::error::$*"; echo "Error: $*" >&2; exit 1; }

RELEASE_TAG="$(jq -er .version "$PROJECT_ROOT/pak.json")"
VERSION="${RELEASE_TAG#v}"
printf '%s' "$VERSION" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$' \
    || fail "pak.json .version '$RELEASE_TAG' is not a MAJOR.MINOR.PATCH release tag."

echo "Release version: $VERSION (tag $RELEASE_TAG)"

# Keep the original mlp1 entry first and untouched in pakrat.json.
FIRST_PLATFORM="$(jq -er '.leaf.packages[0].platform' "$PROJECT_ROOT/pakrat.json")"
[ "$FIRST_PLATFORM" = "mlp1" ] \
    || fail "pakrat.json .leaf.packages[0].platform is '$FIRST_PLATFORM' (must remain 'mlp1')."

PKG_COUNT="$(jq -er '.leaf.packages | length' "$PROJECT_ROOT/pakrat.json")"
[ "$PKG_COUNT" -eq 3 ] \
    || fail "pakrat.json .leaf.packages has $PKG_COUNT entries (expected 3: mlp1, mlp1-xylem, rgdsplus-xylem)."

check_pakrat_entry() {
    local platform="$1"
    local expected_artifact="$2"
    local expected_dir="build/$platform/package/SDLReader.pak"
    local matches
    matches="$(jq -er --arg p "$platform" '[.leaf.packages[] | select(.platform == $p)] | length' "$PROJECT_ROOT/pakrat.json")"
    [ "$matches" -eq 1 ] \
        || fail "pakrat.json must contain exactly one entry for platform '$platform' (found $matches)."

    local entry_version entry_artifact entry_install entry_manifest entry_dir
    entry_version="$(jq -er --arg p "$platform" '.leaf.packages[] | select(.platform == $p) | .version' "$PROJECT_ROOT/pakrat.json")"
    entry_artifact="$(jq -er --arg p "$platform" '.leaf.packages[] | select(.platform == $p) | .artifact_name' "$PROJECT_ROOT/pakrat.json")"
    entry_install="$(jq -er --arg p "$platform" '.leaf.packages[] | select(.platform == $p) | .install_name' "$PROJECT_ROOT/pakrat.json")"
    entry_manifest="$(jq -er --arg p "$platform" '.leaf.packages[] | select(.platform == $p) | .runtime_manifest_path' "$PROJECT_ROOT/pakrat.json")"
    entry_dir="$(jq -er --arg p "$platform" '.leaf.packages[] | select(.platform == $p) | .package_dir' "$PROJECT_ROOT/pakrat.json")"

    [ "$entry_version" = "$VERSION" ] \
        || fail "pakrat.json ($platform) version '$entry_version' does not match release version '$VERSION'."
    [ "$entry_artifact" = "$expected_artifact" ] \
        || fail "pakrat.json ($platform) artifact_name '$entry_artifact' is not '$expected_artifact'."
    [ "$entry_install" = "SDLReader.pak" ] \
        || fail "pakrat.json ($platform) install_name '$entry_install' is not 'SDLReader.pak'."
    [ "$entry_manifest" = "pak.json" ] \
        || fail "pakrat.json ($platform) runtime_manifest_path '$entry_manifest' is not 'pak.json'."
    [ "$entry_dir" = "$expected_dir" ] \
        || fail "pakrat.json ($platform) package_dir '$entry_dir' is not '$expected_dir'."
}

check_pakrat_entry "mlp1" "SDLReader.leaf-mlp1.pak.zip"
check_pakrat_entry "mlp1-xylem" "SDLReader.mlp1-xylem.pak.zip"
check_pakrat_entry "rgdsplus-xylem" "SDLReader.rgdsplus-xylem.pak.zip"

check_built_pak() {
    local pak_dir="$1"
    local expected_platform="$2"

    [ -f "$pak_dir/pak.json" ] || fail "$pak_dir/pak.json is missing."
    [ -x "$pak_dir/bin/sdl_reader_cli" ] || fail "$pak_dir/bin/sdl_reader_cli is missing or not executable."
    [ -x "$pak_dir/launch.sh" ] || fail "$pak_dir/launch.sh is missing or not executable."
    [ -n "$(find "$pak_dir/fonts" -maxdepth 1 -type f -name '*.ttf' -print -quit)" ] \
        || fail "$pak_dir/fonts has no bundled .ttf fonts."

    local built_version built_platform
    built_version="$(jq -er .pak_version "$pak_dir/pak.json")"
    built_platform="$(jq -er .platform "$pak_dir/pak.json")"
    [ "$built_version" = "$VERSION" ] \
        || fail "$pak_dir/pak.json pak_version '$built_version' does not match release version '$VERSION'."
    [ "$built_platform" = "$expected_platform" ] \
        || fail "$pak_dir/pak.json platform '$built_platform' does not match expected '$expected_platform'."

    case "$expected_platform" in
        *-xylem)
            if jq -e 'has("min_jawaka_version")' "$pak_dir/pak.json" >/dev/null; then
                fail "$pak_dir/pak.json must not declare min_jawaka_version for Xylem."
            fi
            if [ -d "$pak_dir/lib" ] && [ -n "$(find "$pak_dir/lib" -maxdepth 1 -name '*.so*' -print -quit)" ]; then
                fail "$pak_dir/lib must not bundle system shared libraries on Xylem."
            fi
            local name
            for name in SDLReader MuPDF libarchive libwebp bzip2 xz lz4 zstd; do
                [ -s "$pak_dir/licenses/$name.txt" ] || fail "$pak_dir/licenses/$name.txt is missing."
            done
            ;;
    esac

    echo "Built pak ($expected_platform): pak_version=$built_version, platform=$built_platform"
}

if [ -n "$EXPLICIT_PAK_DIR" ]; then
    [ -d "$EXPLICIT_PAK_DIR" ] || fail "Built pak directory not found: $EXPLICIT_PAK_DIR"
    if [ -z "$EXPLICIT_PLATFORM" ]; then
        case "$EXPLICIT_PAK_DIR" in
            */build/mlp1-xylem/*|build/mlp1-xylem/*) EXPLICIT_PLATFORM="mlp1-xylem" ;;
            */build/rgdsplus-xylem/*|build/rgdsplus-xylem/*) EXPLICIT_PLATFORM="rgdsplus-xylem" ;;
            *) EXPLICIT_PLATFORM="mlp1" ;;
        esac
    fi
    check_built_pak "$EXPLICIT_PAK_DIR" "$EXPLICIT_PLATFORM"
else
    for platform in mlp1 mlp1-xylem rgdsplus-xylem; do
        pak_dir="$PROJECT_ROOT/build/$platform/package/SDLReader.pak"
        if [ -d "$pak_dir" ]; then
            check_built_pak "$pak_dir" "$platform"
        else
            echo "Note: $pak_dir not present - skipping the built-pak check for $platform."
        fi
    done
fi

echo "Leaf release metadata is consistent at $VERSION."
