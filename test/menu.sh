#!/bin/bash
# What a new user enters, on the PC, in a few seconds: the parts (setup.cpp), and the buttons in the settings (menu.cpp).
set -euo pipefail; cd "$(dirname "$(realpath "$0")")/.."; O=build/menu-o; mkdir -p $O; S="-g -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc"
for f in monero_address price connection pool btc; do gcc -std=gnu11 -O2 $S -c src/$f.c -o $O/$f.o & done; for f in src/menu test/setup test/menu; do g++ -std=c++20 $S -c $f.cpp -o $O/$(basename $(dirname $f))-$(basename $f).o & done; wait
# pool.c brings address_script; its saving is replaced by the test's.
objcopy --weaken $O/pool.o
g++ -fsanitize=address,undefined $O/test-setup.o $O/monero_address.o $O/price.o $O/connection.o -pthread -o build/setup; g++ -fsanitize=address,undefined $O/test-menu.o $O/src-menu.o $O/{monero_address,price,connection,pool,btc}.o -pthread -o build/menu
timeout 30 build/setup build; timeout 30 build/menu build; echo "all passed"
