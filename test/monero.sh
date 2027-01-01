#!/bin/bash
# Monero with its practice pool, on the PC: with the address checker and with the thread checker at the same time (about 1 minute).
# "test/monero.sh real [threads] [seconds]": a little real mining through the relay, to see that the pool agrees with our answers.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")/.."; ./build-randomx.sh host
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; F="-g -Wall -Wextra -Werror -Isrc"
make_it() { gcc -std=gnu11 -O2 $F $2 -c src/monero_pool.c -o $T/$1.pool.o; gcc -std=gnu11 -O2 $F $2 -c src/btc.c -o $T/$1.btc.o; gcc -std=gnu11 -O2 $F $2 -c src/monero_address.c -o $T/$1.address.o
  g++ -std=c++20 -O1 $F $2 -Ideps/RandomX/src test/monero.cpp src/monero.cpp $T/$1.pool.o $T/$1.address.o $T/$1.btc.o build/host/librandomx.a -pthread -o build/monero-$1; }
if [ "${1:-}" = real ]; then make_it real -O2; echo "${ADDRESS:?your Monero address}" > $T/real.txt; RELAY=${RELAY:?its address} timeout 200 build/monero-real "$T/real.txt" real "${2:-4}" "${3:-60}"; exit; fi
make_it address -fsanitize=address,undefined & A=$!; make_it thread -fsanitize=thread & B=$!; wait $A; wait $B
run() { local p=$2; test/nobody.sh > $T/$1.txt; NEWKEY=$T/$1.key python3 test/fake_monero.py $p $3 170 > $T/$1.pool & local P=$!; sleep 0.5
  NEWKEY=$T/$1.key MONERO_PORT=$p ASAN_OPTIONS=detect_leaks=0 timeout 160 setarch -R build/monero-$4 $T/$1.txt $3 > $T/$1.log 2>&1 || echo "FAILED: exit $?" >> $T/$1.log; kill $P; }
run address 34361 good address & run thread 34362 good thread & run deny 34363 deny address & wait
for t in address thread deny; do echo "== $t"; grep -vE "threads run at" $T/$t.log; tail -1 $T/$t.pool; done
if grep -qE "FAILED|Sanitizer|runtime error" $T/*.log; then echo "NOT all passed"; exit 1; fi; echo "all passed"
