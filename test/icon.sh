#!/bin/bash
# Draws the app's icon (sce_sys/icon0.png) with the app's own cube. Argument: how hot, 0 to 1 (0.7 = 76 C); then where to put it, then for how many seconds the blocks have been joining, and a seed.
# Uses the objects of an earlier preview.sh run.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")/.."; K=deps/ui; O=build/host
I="-I$K/src -I$K/host -I$K/third_party -Ibuild -Isrc"
for f in src/scene src/soma src/screen test/preview; do g++ -std=c++20 -O1 -w -g -fsanitize=address,undefined -DGL_GLEXT_PROTOTYPES=1 $I -c $f.cpp -o $O/_$(basename $f).o & done; wait
g++ -fsanitize=address,undefined $O/*.o -lEGL -lGL -lvulkan -pthread -o build/preview
ASAN_OPTIONS=detect_leaks=0 build/preview deps/ps5lm/fonts "${2:-sce_sys/icon0.png}" icon "${1:-0.7}" "${3:-40}" "${4:-1}"
