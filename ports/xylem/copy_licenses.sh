#!/usr/bin/env bash
# Copy the licences of SDLReader and of everything linked into its binary.
# Run after the build, which fetches the libraries into this folder.
#
# Usage: DEST=<SDLReader.pak directory> copy_licenses.sh
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${DEST:?set DEST to the SDLReader.pak directory}/licenses"
mkdir -p "$OUT"

copy() { cp "$1" "$OUT/$2"; chmod 644 "$OUT/$2"; }

copy "$HERE/../../LICENSE" SDLReader.txt
copy "$HERE/mupdf/COPYING" MuPDF.txt
copy "$HERE/mupdf/thirdparty/freetype/docs/FTL.TXT" FreeType.txt
copy "$HERE/mupdf/thirdparty/harfbuzz/COPYING" HarfBuzz.txt
copy "$HERE/mupdf/thirdparty/jbig2dec/LICENSE" jbig2dec.txt
copy "$HERE/mupdf/thirdparty/libjpeg/README" libjpeg.txt
copy "$HERE/mupdf/thirdparty/openjpeg/LICENSE" OpenJPEG.txt
copy "$HERE/mupdf/thirdparty/zlib/LICENSE" zlib.txt
copy "$HERE/mupdf/thirdparty/lcms2/LICENSE" LittleCMS.txt
copy "$HERE/mupdf/thirdparty/gumbo-parser/COPYING" Gumbo.txt
copy "$HERE/mupdf/resources/fonts/droid/NOTICE" DroidSansFallback.txt
copy "$HERE/libarchive-3.7.2/COPYING" libarchive.txt
copy "$HERE/libwebp-1.3.2/COPYING" libwebp.txt
copy "$HERE/bzip2-1.0.8/LICENSE" bzip2.txt
copy "$HERE/xz-5.4.6/COPYING" xz.txt
copy "$HERE/lz4-1.9.4/lib/LICENSE" lz4.txt
copy "$HERE/zstd-1.5.6/LICENSE" zstd.txt
copy "$HERE/nuklear-xylem/LICENSE" Nuklear.txt
