#!/bin/bash
# Pool client against a practice pool: good work, a pool that keeps the reward, a dropped connection, nonsense, a bad or missing address,
# and an address typed (typed) or changed (switched) while it runs.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")/.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
gcc -std=gnu11 -O3 -march=native -Isrc -c src/btc.c -o build/btc-fast.o
gcc -std=gnu11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc test/pool_test.c src/pool.c src/connection.c build/btc-fast.o -pthread -o build/pool-test
P=34330; for m in good win thief drop junk badaddress noaddress typed switched moved; do
  P=$((P + 1)); mkdir $T/$m; echo bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4 > $T/$m/address.txt
  [ $m = badaddress ] && echo bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t5 > $T/$m/address.txt; case $m in noaddress|typed) rm $T/$m/address.txt;; esac
  N=; case $m in typed) N=bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4;; moved) N=moved;; switched) N=bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqzk5jj0;; esac
  (python3 test/fake_pool.py $P $m 14 > $T/$m/pool & sleep 1; POOL_PORT=$P ASAN_OPTIONS=detect_leaks=0 build/pool-test $T/$m/address.txt 10 $N > $T/$m/log 2>&1 || echo "exit $?" >> $T/$m/log; wait) &
done; wait
for m in good win thief drop junk badaddress noaddress typed switched moved; do echo "== $m"; grep -vE '^PASS' $T/$m/log | cut -c1-170 | awk '!/turned down|BLOCK FOUND/ || n++ < 2'; cat $T/$m/pool; [ -f $T/$m/winner.txt ] && echo "winner.txt: $(grep -c ^sent $T/$m/winner.txt) wins written"; done; true
