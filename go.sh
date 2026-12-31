#!/bin/bash
# One round: compile, upload, and swap in as soon as the app is closed (it may stay open until then). About 20 s.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")"
./build.sh > build/build.txt 2>&1 || { grep -E 'error|undefined|failed' build/build.txt | head -20; exit 1; }
python3 -u update.py | grep --line-buffered -E 'after|differs|not '
