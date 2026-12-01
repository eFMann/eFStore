#!/bin/bash
# tools/embed_assets.sh
# Run this whenever you add or change assets
# Requires: xxd (standard on Linux/macOS)

set -e

ASSETS_DIR="$(dirname "$0")/../assets"
OUT_DIR="$(dirname "$0")/../src/assets"

mkdir -p "$OUT_DIR"

embed() {
    local input="$1"       # e.g. assets/logo.png
    local var_name="$2"    # e.g. g_asset_logo
    local out_file="$3"    # e.g. src/assets/logo.h

    echo "  Embedding $input → $out_file ($var_name)"

    # xxd -i generates:
    #   unsigned char <name>[] = { 0x89, 0x50, ... };
    #   unsigned int  <name>_len = 1234;
    xxd -i "$input" \
    | sed "s/unsigned char .*/unsigned char $var_name[] = {/" \
    | sed "s/unsigned int .*/unsigned int ${var_name}_len;/" \
    > "$out_file"

    # Append the length properly
    local size
    size=$(wc -c < "$input")
    echo "unsigned int ${var_name}_len = ${size};" >> "$out_file"
}

echo "=== eFStore Asset Embedder ==="

embed "$ASSETS_DIR/logo.png"      g_asset_logo      "$OUT_DIR/logo.h"
embed "$ASSETS_DIR/cross.png"     g_asset_cross     "$OUT_DIR/cross.h"
embed "$ASSETS_DIR/circle.png"    g_asset_circle    "$OUT_DIR/circle.h"
embed "$ASSETS_DIR/triangle.png"  g_asset_tri       "$OUT_DIR/triangle.h"
embed "$ASSETS_DIR/l1r1.png"      g_asset_l1r1      "$OUT_DIR/l1r1.h"
embed "$ASSETS_DIR/placeholder.png" g_asset_placeholder "$OUT_DIR/placeholder.h"

echo ""
echo "=== Done. Headers written to $OUT_DIR ==="
echo "Make sure CMakeLists.txt includes src/assets/"