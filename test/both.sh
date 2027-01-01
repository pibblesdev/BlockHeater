#!/bin/bash
# Both miners in the whole app on the PC (build it first with test/preview.sh): the readings vanish, come back, get too hot.
# Each problem starts when the log shows that Monero is working. Its processor time must then stand still. About 90 s.
# Run: unshare -rnpmf --mount-proc --kill-child test/both.sh
set -euo pipefail
cd "$(dirname "$(realpath "$0")")/.."
ip link set lo up
mount -t tmpfs none build/data          # its own settings and logs
mkdir -p build/both
printf 'watts=130\nfan=75\nmonero=1\n' > build/data/settings.conf
test/nobody.sh > build/data/monero.txt
python3 test/fake_monero.py 34352 good 115 > build/both-pool.txt 2>&1 & POOL=$!
build/sensor-host > /dev/null 2>&1 & SENSOR=$!
MONERO_PORT=34352 NEWS_PORT=34351 POOL_PORT=34350 ASAN_OPTIONS=detect_leaks=0 timeout 110 build/preview deps/ps5lm/fonts build/both 105 > build/both.txt 2>&1 & APP=$!
trap 'kill $SENSOR $APP $POOL 2>/dev/null || true' EXIT
wait_for() { for _ in $(seq 400); do grep -q "$1" build/both.txt && return; sleep 0.2; done; echo "FAILED: never saw \"$1\""; tail -5 build/both.txt; exit 1; }
# Processor time (hundredths of a second) of the low-priority threads, which are Monero's.
low() { cat /proc/"$(pgrep -x preview)"/task/*/stat 2>/dev/null | sed 's/^.*) //' | awk '$17 == 19 {t += $12 + $13} END {print t + 0}'; }
used() { local a; a=$(low); sleep 2; echo $(($(low) - a)); }
# Waiting threads only look at the clock, 50 times a second each: about 4 in all (measured 2027-01-01). One that still mined would add about 200.
expect() { echo "$3: $1 hundredths of a second in 2 s"; if [ "$2" = working ]; then [ "$1" -gt 100 ]; else [ "$1" -le 10 ]; fi || { echo FAILED; exit 1; }; }

wait_for "monero: the pool accepted"
sleep 1
expect "$(used)" working "Monero works"
kill $SENSOR
wait_for "paused: no temperature"
sleep 0.5
expect "$(used)" still "readings gone"
HOT=1 build/sensor-host > /dev/null 2>&1 & SENSOR=$!
wait_for "running again"
sleep 0.5
expect "$(used)" working "readings back"
wait_for "paused: cooling down"
sleep 0.3
wait_for "too hot"
wait_for "finished, GPU idle"
[ "$(low)" = 0 ] || { echo "FAILED: Monero's threads are still there"; exit 1; }
echo "too hot: all Monero threads are gone"
if grep -E "Sanitizer|runtime error" build/both.txt; then exit 1; fi
tail -1 build/both-pool.txt
echo "all passed"
