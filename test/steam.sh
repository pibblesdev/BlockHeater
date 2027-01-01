#!/bin/bash
# The steam over the sculpture, for ten played minutes, in a few seconds. Needs the parts of test/preview.sh.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")/.."; K=deps/ui; O=build/host; F="-std=c++20 -g -fsanitize=address,undefined -DGL_GLEXT_PROTOTYPES=1 -I$K/src -I$K/host -I$K/third_party -Ibuild -Isrc"; mkdir -p build/page-o
g++ $F -O2 -Wall -Wextra -Werror -c src/soma.cpp -o build/page-o/steam-soma.o & g++ $F -O2 -Wall -Wextra -Werror -c src/scene.cpp -o build/page-o/steam-scene.o & g++ $F -O2 -Wall -Wextra -Werror -c test/steam.cpp -o build/page-o/steam.o & wait
g++ -fsanitize=address,undefined build/page-o/{steam,steam-soma,steam-scene}.o $(ls $O/*.o | grep -v '/_') -lEGL -lGL -pthread -o build/steam
timeout 50 build/steam; echo "all passed"
