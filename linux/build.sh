#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LINUX_DIR="$ROOT/linux"
GEN_DIR="$LINUX_DIR/src/generated"
DIST_DIR="$ROOT/dist/linux"

mkdir -p "$GEN_DIR" "$DIST_DIR/shaders"

glslangValidator -V --vn kCompositeVertSpv "$LINUX_DIR/shaders/composite.vert" -o "$GEN_DIR/composite_vert_spv.hpp"
glslangValidator -V --vn kCompositeFragSpv "$LINUX_DIR/shaders/composite.frag" -o "$GEN_DIR/composite_frag_spv.hpp"

g++ -std=c++20 -O2 -fPIC -shared -Wall -Wextra -Werror \
    -fvisibility=hidden -fvisibility-inlines-hidden -static-libstdc++ -static-libgcc \
    -I"$LINUX_DIR/src" -I"$ROOT/shared" \
    "$LINUX_DIR/src/linux_config.cpp" \
    "$LINUX_DIR/src/vk_presenter.cpp" \
    "$LINUX_DIR/src/gl_preload.cpp" \
    -o "$DIST_DIR/libopenmw_true_hdr.so" \
    -ldl -Wl,--no-undefined -Wl,--exclude-libs,ALL -Wl,--version-script="$LINUX_DIR/exports.map"
strip --strip-unneeded "$DIST_DIR/libopenmw_true_hdr.so"

cp -f "$LINUX_DIR/openmw_hdr.ini" "$DIST_DIR/openmw_hdr.ini"
cp -f "$ROOT/shaders/true_hdr.omwfx" "$DIST_DIR/shaders/true_hdr.omwfx"
cp -f "$LINUX_DIR/LINUX_README.txt" "$DIST_DIR/LINUX_README.txt"
cp -f "$LINUX_DIR/install.sh" "$DIST_DIR/install.sh"
chmod 755 "$DIST_DIR/install.sh"
cp -f "$ROOT/LICENSE" "$DIST_DIR/LICENSE"

echo "Build succeeded: $DIST_DIR/libopenmw_true_hdr.so"
ls -lh "$DIST_DIR/libopenmw_true_hdr.so"
ldd "$DIST_DIR/libopenmw_true_hdr.so"
