#!/bin/bash
# Builds the PS5 graphics driver (RADV) and the app runtime at the versions PS5LM pins.
# Packages: see the apt list in PS5LM's .github/workflows/native-build.yml (Debian trixie).
set -euo pipefail
D="$(dirname "$(realpath "$0")")/deps"; S="$D/src"; V="$S/PS5_Vulkan"
export PATH="/usr/lib/llvm-19/bin:$PATH" LLVM_CONFIG=/usr/lib/llvm-19/bin/llvm-config BUILD_JOBS="${BUILD_JOBS:-9}"
export PS5_PAYLOAD_SDK_FORK="$S/PS5_PayloadSDK" PS5_VULKAN_ROOT="$V"
Z="$V/.deps/native/zlib/zlib-1.3.2.tar.gz"; mkdir -p "$(dirname "$Z")"
[ -f "$Z" ] || curl -fsSL -o "$Z" https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz
echo "bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16  $Z" | sha256sum -c --quiet
echo "== sdk"; bash "$V/tools/setup-native-dependencies.sh"
export PS5_PAYLOAD_SDK="$V/.deps/native/ps5-payload-sdk"
echo "== libc"; make -C "$V" libc
mkdir -p "$V/build/host"; cp "$V/build/runtime-shim/ps5-native-tool" "$V/build/host/"
echo "== mesa"
M="$S/PS5_Mesa"; base=1ba9874f478657ccf6da72ce55f0260164cc0bd0; want=97859a72269931a8e03df0de999c6960dc21eed0
[ "$(git -C "$M" rev-parse HEAD)" != $base ] || git -C "$M" -c user.name='PS5LM CI' -c user.email='ci@ps5lm.invalid' \
  -c commit.gpgsign=false am -q --committer-date-is-author-date "$D"/patches/mesa/*.patch
[ "$(git -C "$M" rev-parse HEAD)" = $want ] || { echo "unexpected Mesa revision" >&2; exit 1; }
printf '#!/bin/sh\nexec /usr/bin/ninja -j %s "$@"\n' "$BUILD_JOBS" > "$D/ninja"; chmod +x "$D/ninja"
NINJA="$D/ninja" PS5_MESA_FORK="$M" PS5_MESA_REVISION=$want bash "$V/tools/build-radv.sh" release
echo "== randomx"      # Monero's hash, v1.2.1
R="$D/RandomX"; [ -d "$R" ] || git clone -q https://github.com/tevador/RandomX "$R"
git -C "$R" checkout -q 102f8acf90a7649ada410de5499a7ec62e49e1da
echo "== done"
