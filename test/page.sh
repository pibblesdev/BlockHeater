#!/bin/bash
# Pictures of the page with made-up numbers in build/page, in a few seconds. Run test/preview.sh once before, for the kit.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")/.."; K=deps/ui; O=build/host; mkdir -p build/page build/page-o
F="-std=c++20 -O1 -g -fsanitize=address,undefined -DGL_GLEXT_PROTOTYPES=1 -I$K/src -I$K/host -I$K/third_party -Ibuild -Isrc"; W="-Wall -Wextra -Werror"
for f in monero_address price connection; do gcc -std=gnu11 -O2 -fsanitize=address,undefined $W -Isrc -c src/$f.c -o build/page-o/$f.o & done; for f in screen menu scene soma dancer; do g++ $F $W -c src/$f.cpp -o build/page-o/$f.o & done; g++ $F -w -c test/page.cpp -o build/page-o/page.o & wait
g++ -fsanitize=address,undefined build/page-o/{screen,menu,scene,soma,dancer,page,monero_address,price,connection}.o $(ls $O/*.o | grep -v '/_') -lEGL -lGL -pthread -o build/page-test
ASAN_OPTIONS=detect_leaks=0 timeout 90 build/page-test deps/ps5lm/fonts build/page 2>&1 | grep -v HUI
