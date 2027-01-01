#!/bin/bash
# Runs the app on the PC with a fake sensor and a practice pool; pictures go to build/shots. Argument: seconds of heating.
set -euo pipefail
cd "$(dirname "$(realpath "$0")")/.."; K=deps/ui; O=build/host; mkdir -p $O build/shots build/data; rm -f build/shots/*
echo "seconds=${1:-6}" > build/data/test.conf
printf 'watts=130\nfan=75\nmonero=%s\nrat=1\n' "${MONERO:-0}" > build/data/settings.conf      # MONERO=1: both miners
./build-randomx.sh host
export K O
I="-I$K/src -I$K/host -I$K/third_party -Ibuild -Isrc"
glslc -O --target-env=vulkan1.1 -mfmt=num -o build/sha256d.inc src/sha256d.comp
find $K/src/gfx $K/src/ui $K/src/core $K/src/third_party $K/host/platform_host.cpp -name '*.cpp' -o -name '*.c' | xargs -P 8 -I{} bash -c '
  o=$O/$(echo {} | tr / _).o; [ $o -nt {} ] && exit 0
  case {} in *.c) gcc -std=c11 -O2 -w -I$K/src -c {} -o $o;; *) g++ -std=c++20 -O1 -w -DGL_GLEXT_PROTOTYPES=1 -I$K/src -I$K/host -I$K/third_party -c {} -o $o;; esac'
S="-g -fsanitize=address,undefined"; W="-Wall -Wextra -Werror"
gcc -std=gnu11 -O3 -march=native $W $I -c src/btc.c -o $O/_btc.o &   # without the checker: 8 million hashes
for f in miner gpu metrics pool monero_pool monero_address price connection news; do gcc -std=gnu11 -O2 $W $S $I -c src/$f.c -o $O/_$f.o & done
g++ -std=c++20 -O1 $W $S -Isrc -Ideps/RandomX/src -c src/monero.cpp -o $O/_monero.o &
g++ -std=c++20 -O1 $W $S -DGL_GLEXT_PROTOTYPES=1 $I -c src/screen.cpp -o $O/_screen.o &
g++ -std=c++20 -O1 $W $S -DGL_GLEXT_PROTOTYPES=1 $I -c src/menu.cpp -o $O/_menu.o &
g++ -std=c++20 -O1 $W $S -DGL_GLEXT_PROTOTYPES=1 $I -c src/scene.cpp -o $O/_scene.o &
g++ -std=c++20 -O1 $W $S -DGL_GLEXT_PROTOTYPES=1 $I -c src/soma.cpp -o $O/_soma.o &
g++ -std=c++20 -O1 $W $S -DGL_GLEXT_PROTOTYPES=1 $I -c src/dancer.cpp -o $O/_dancer.o &
g++ -std=c++20 -O1 -w $S -DGL_GLEXT_PROTOTYPES=1 $I -c test/preview.cpp -o $O/_preview.o & 
wait
g++ -fsanitize=address,undefined $O/*.o $O/librandomx.a -lEGL -lGL -lvulkan -pthread -o build/preview
gcc -std=gnu11 -O2 $W src/sensor.c -o build/sensor-host
(sleep 1.5; exec timeout 100 build/sensor-host > build/sensor.txt 2>&1) &
echo bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4 > build/data/address.txt      # the example address from BIP173
test/nobody.sh > build/data/monero.txt; rm -f build/data/prices.conf
(exec timeout 100 python3 test/fake_pool.py 34350 ${POOL:-good} 85 > build/pool.txt 2>&1) &
POOLPID=$!
(exec timeout 100 python3 -c '
import socket
s = socket.create_server(("127.0.0.1", 34351))
while True:
    c, _ = s.accept(); c.sendall(open("test/news.txt", "rb").read()); c.close()') &
NEWSPID=$!
(exec timeout 100 python3 test/fake_monero.py 34352 good 85 > build/monero-pool.txt 2>&1) &
MONEROPID=$!; trap 'pkill -P $MONEROPID 2>/dev/null || true; kill $MONEROPID 2>/dev/null || true; pkill -P $POOLPID 2>/dev/null || true; pkill -P $NEWSPID 2>/dev/null || true; kill $NEWSPID $POOLPID 2>/dev/null || true' EXIT       # or the next run finds its port taken
MONERO_PORT=34352 NEWS_PORT=34351 POOL_PORT=34350 ASAN_OPTIONS=detect_leaks=0 timeout 100 build/preview deps/ps5lm/fonts build/shots 90
