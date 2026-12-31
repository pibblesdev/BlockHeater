#!/bin/bash
# Packs build/PPSA99580 (made by build.sh) into build/BlockHeater-<version>.zip, with the licences and where the source of every part is.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")"; V=$(sed -n 's/^#define HEATER_VERSION "\(.*\)"/\1/p' src/view.h)
N=BlockHeater-$V; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; D=$T/$N; mkdir -p "$D/licences"
cp -r build/PPSA99580 "$D/"; rm -f "$D/PPSA99580/rat-dance.gif"      # not ours to hand out
strings build/PPSA99580/eboot.bin | grep -xF "$V" > /dev/null || { echo "the build is not $V"; exit 1; }
! cat "$D"/PPSA99580/eboot.bin "$D"/PPSA99580/payloads/* | strings | grep -F "$HOME" || { echo "names from this PC in the app"; exit 1; }
cp LICENSE "$D/licences/BlockHeater, PS5LM, ps5-homebrew-ui, fan_target (GPL-3.0).txt"; cp deps/RandomX/LICENSE "$D/licences/RandomX.txt"
cp deps/src/PS5_Vulkan/NOTICE.md "$D/licences/PS5_Vulkan-NOTICE.md"; cp deps/src/PS5_PayloadSDK/LICENSE "$D/licences/ps5-payload-sdk.txt"
cp deps/gl/ps5-opengl-sdk-1.0.0/THIRD_PARTY_NOTICES.md "$D/licences/ps5-opengl-NOTICES.md"; cp -r deps/gl/ps5-opengl-sdk-1.0.0/LICENSES "$D/licences/ps5-opengl"
cp docs/SOURCES.md "$D/licences/"; cp docs/INSTALL.txt "$D/"
rm -f "build/$N.zip"; python3 - "$T" "$N" "build/$N.zip" <<'P'      # keeps the permissions, leaves out times and owners
import os, sys, zipfile
top, name, out = sys.argv[1:]
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for root, dirs, files in sorted(os.walk(top + '/' + name)):
        dirs.sort()
        for n in sorted(files):
            p = os.path.join(root, n); i = zipfile.ZipInfo(os.path.relpath(p, top), (2026, 1, 1, 0, 0, 0))
            i.external_attr = (0o100755 if os.access(p, os.X_OK) else 0o100644) << 16; i.compress_type = zipfile.ZIP_DEFLATED
            with open(p, 'rb') as f: z.writestr(i, f.read())
P
(cd build && sha256sum "$N.zip" > "$N.zip.sha256" && cat "$N.zip.sha256" && ls -la "$N.zip")
