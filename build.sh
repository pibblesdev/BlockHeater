#!/bin/bash
# Builds the Block Heater app folder (build/PPSA99580) with heater-sensor.elf inside. Run build-deps.sh once before.
# The steps follow PS5_Vulkan's tools/build-radv-title.sh and, for the screen, PS5LM's scripts/build-app.sh.
set -euo pipefail
H="$(dirname "$(realpath "$0")")"; V="$H/deps/src/PS5_Vulkan"; SDK="$V/.deps/native/ps5-payload-sdk"
export PATH="/usr/lib/llvm-19/bin:$PATH" LLVM_CONFIG=/usr/lib/llvm-19/bin/llvm-config PS5_PAYLOAD_SDK="$SDK" V
A="$V/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"; INC="$V/.deps/native/radv-release/include"
N="$V/tooling/native"; T="$V/build/host/ps5-native-tool"; O="$H/build/ps5"; L="$SDK/bin/prospero-lld"
GL="$H/deps/gl/ps5-opengl-sdk-1.0.0/sdk"; K="$H/deps/ui"; P5="$H/deps/ps5lm"
mkdir -p "$O/kit" "$O/gl"
cc() { sh "$V/tooling/prospero-clang18" "$@"; }
cxx() { PS5_CLANG=clang++ sh "$V/tooling/prospero-clang18" -std=c++20 -O2 -ffunction-sections -fdata-sections "$@"; }
export -f cxx

"$H/../toolchain/ps5cc" -std=c11 -O2 -Wall -Wextra -Werror -DFANTARGET_TARGET_C=80 -o "$H/fan-target/fan_target.elf" "$H/fan-target/main.c" -lkernel_sys || exit 1
"$H/../toolchain/ps5cc" -O2 -Wall -Wextra -Werror -fstack-protector-strong -o "$H/build/heater-sensor.elf" "$H/src/sensor.c" -lkernel_sys ||
  { echo "helper failed" >&2; exit 1; }

for a in open close; do      # small ELFs that open and close the app from the PC
  "$H/../toolchain/ps5cc" -O2 -Wall -Wextra -Werror '-DTITLE="PPSA99580"' -o "$H/build/$a-blockheater.elf" "$H/tools/$a-app.c" -lSceSystemService -lSceUserService || exit 1
done
"$H/build-randomx.sh"
glslc -O --target-env=vulkan1.1 -mfmt=num -o "$H/build/sha256d.inc" "$H/src/sha256d.comp"
jobs=()
for f in miner btc gpu metrics pool monero_pool monero_address price connection news; do cc -std=gnu11 -O2 -Wall -Wextra -Werror -I "$INC" -I "$H/build" -c "$H/src/$f.c" -o "$O/$f.o" & jobs+=($!); done
cc -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$N/app_crt.cpp" -o "$O/app_crt.o"

# The screen: PS5LM's display code and runtime, the kit, and our page.
export KF="-DGL_GLEXT_PROTOTYPES=1 -I$K/src -I$K/third_party -I$GL/include -I$P5 -I$H/src"
cxx -fexceptions -fcxx-exceptions -c "$P5/cpp_runtime.cpp" -o "$O/app_cpp_runtime.o"
cxx -fexceptions -fcxx-exceptions $KF -c "$P5/display.cpp" -o "$O/display.o"
# PS5LM's stand-ins for libc functions an app gets as null. An archive, so that --exclude-libs keeps them local.
cc -std=gnu11 -O2 -w -c "$P5/compat_app.c" -o "$O/compat_app.o"; rm -f "$O/libcompat.a"; llvm-ar rcs "$O/libcompat.a" "$O/compat_app.o"
cxx -fexceptions -fcxx-exceptions -Wall -Wextra -I "$H/deps/RandomX/src" -c "$H/src/monero.cpp" -o "$O/monero.o" & jobs+=($!)
for f in screen menu scene soma dancer app; do cxx -fexceptions -fcxx-exceptions -Wall -Wextra $KF -c "$H/src/$f.cpp" -o "$O/$f.o" & jobs+=($!); done
for j in "${jobs[@]}"; do wait "$j"; done
export K O
{ find "$K"/src/{gfx,ui,core,third_party} -name '*.cpp' -o -name '*.c'; echo "$K/src/platform/ps5/system.cpp"; echo "$K/src/platform/ps5/pad.cpp"; } | sort | xargs -P 8 -I{} bash -c '
  o="$O/kit/$(echo "{}" | sed "s|$K/src/||" | tr / _).o"; [ "$o" -nt "{}" ] && exit 0
  case "{}" in *.c) sh "$V/tooling/prospero-clang18" -std=c11 -O2 -w -I "$K/src" -c "{}" -o "$o";; *) cxx $KF -w -c "{}" -o "$o";; esac || exit 255'
rm -f "$O/libkit.a"; llvm-ar rcs "$O/libkit.a" "$O"/kit/*.o

# ps5-opengl is a Mesa of its own and shares thousands of names with RADV's: linked into one object with only the GL and EGL API visible.
if [ ! -f "$O/gl/libgl.a" ]; then
  mapfile -t libs < <(sed -n '/GROUP (/,/)/p' "$GL/lib/libPS5OpenGL.a" | grep -oE 'lib[a-z0-9_.]+\.a' | sed "s|^|$GL/lib/|")
  llvm-nm --defined-only -g "$GL"/lib/lib{ps5_opengl_core33,glapi_bridge,glapi}.a 2>/dev/null | awk 'NF>=3 && $2 ~ /[TW]/ {print $3}' |
    grep -E '^(gl|egl)[A-Z]|^ps5_opengl' | sort -u > "$O/gl/api.txt"
  mapfile -t us < <(sed 's/^/-u\n/' "$O/gl/api.txt")
  "$SDK/bin/ld.lld" -r "${us[@]}" -u ps5_agc_gate2_run --start-group "${libs[@]}" --end-group -o "$O/gl/all.o"
  "$SDK/bin/llvm-objcopy" --keep-global-symbols="$O/gl/api.txt" "$O/gl/all.o" "$O/gl/gl_api.o"
  rm -f "$O/gl/all.o"; llvm-ar rcs "$O/gl/libgl.a" "$O/gl/gl_api.o"
fi

# AGC comes from system modules; these stubs only name the imports either driver makes.
[ -f "$O/agc.txt" ] || llvm-nm -u "$O/gl/gl_api.o" "$A" 2>/dev/null | awk '{print $NF}' | grep -E '^sceAgc' | sort -u > "$O/agc.txt"
grep '^sceAgcDriver' "$O/agc.txt" | sed 's/.*/void &(void) {}/' > "$O/libSceAgcDriver.c"
grep -v '^sceAgcDriver' "$O/agc.txt" | sed 's/.*/void &(void) {}/' > "$O/libSceAgc.c"
for l in libSceAgc libSceAgcDriver; do cc -O2 -fPIC -c "$O/$l.c" -o "$O/$l.o"; "$L" --shared -soname "$l.prx" -o "$O/$l.so" "$O/$l.o"; done

source "$V/tools/radv-link.sh"
radv_link_recipe "$V" "$SDK" "$A"
flags=(); for f in "${radv_link_flags[@]}"; do case $f in --defsym=getaddrinfo=*|--defsym=freeaddrinfo=*) ;; *) flags+=("$f");; esac; done
"$L" "${radv_linker_script[@]}" --eh-frame-hdr "${flags[@]}" --wrap=sceAgcInit --version-script "$N/app-symbols.map" --exclude-libs=ALL \
  -e _start -o "$O/pie.elf" "$O"/{app_crt,app_cpp_runtime,app,screen,menu,scene,soma,dancer,display,miner,btc,gpu,metrics,pool,monero_pool,monero_address,price,connection,news,monero}.o --start-group "$O/librandomx.a" "$O/libkit.a" "$O/libcompat.a" "$O/gl/libgl.a" --end-group \
  "$O/libSceAgc.so" "$O/libSceAgcDriver.so" "${radv_link_inputs[@]}" --as-needed "$SDK"/target/lib/*.so
"$T" link --in "$O/pie.elf" --out "$O/eboot.elf" --stub-dir "$SDK/target/lib" --stub "$O/libSceAgc.so" --stub "$O/libSceAgcDriver.so" \
  --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
P="$H/build/PPSA99580"; rm -rf "$P"; mkdir -p "$P"/{sce_sys,sce_module,payloads}
"$T" self --sign --in "$O/eboot.elf" --out "$P/eboot.bin" --magic 0x1D3D154F
cp "$H"/sce_sys/* "$P/sce_sys/"; (cd "$V/runtime" && sha256sum -c --quiet libc.prx.sha256); cp "$V/runtime/libc.prx" "$P/sce_module/"
cp -r "$P5/fonts" "$P/fonts"; for g in "$H"/{assets,private}/rat-dance.gif; do [ ! -f "$g" ] || cp "$g" "$P/"; done; cp "$P5/LICENSE" "$P/LICENSE.txt"; cp "$H/build/heater-sensor.elf" "$H/fan-target/fan_target.elf" "$P/payloads/"
chmod 755 "$P/eboot.bin" "$P/sce_module/libc.prx"
"$T" self --inspect --file "$P/eboot.bin" | grep integrity
ls -l "$P/eboot.bin" "$H/build/heater-sensor.elf"
for n in isatty localeconv mkstemp readlink link symlink getnameinfo accept4 fork; do     # null on the console
  ! llvm-nm -D -u "$O/pie.elf" | grep -qw "$n" || { echo "still imports $n" >&2; exit 1; }
done
