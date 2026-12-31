#!/bin/bash
# Monero's RandomX (deps/RandomX) as a library: build/ps5/librandomx.a, or with "host" build/host/librandomx.a. Rebuilds only what changed.
set -euo pipefail; cd "$(dirname "$(realpath "$0")")"; H=$PWD; R=$H/deps/RandomX/src; V=$H/deps/src/PS5_Vulkan
if [ "${1:-}" = host ]; then O=$H/build/host/randomx; C="gcc -march=native -DHOST"; X="g++ -march=native"
else
  O=$H/build/ps5/randomx; C="sh $V/tooling/prospero-clang18 -march=znver2"; X="env PS5_CLANG=clang++ sh $V/tooling/prospero-clang18 -march=znver2 -fexceptions -fcxx-exceptions"
  export PATH="/usr/lib/llvm-19/bin:$PATH" LLVM_CONFIG=/usr/lib/llvm-19/bin/llvm-config PS5_PAYLOAD_SDK="$V/.deps/native/ps5-payload-sdk" V
fi
mkdir -p $O
# RandomX copies its snippets of code, and a PS5 app can't read its own code: so they are stored as data. Only the last one runs in place.
sed -E -e 's/^\s*\.text.*|^\s*\.section \.text.*/.section .rodata.templates,"a",@progbits/' -e 's/^DECL\(randomx_reciprocal_fast\):/.text\n&/' $R/jit_compiler_x86_static.S > $O/templates_from_randomx.inc
C="$C -ffile-prefix-map=$H=." X="$X -ffile-prefix-map=$H=."      # no folder names of this PC in the app
export O C X I="-I$R -I$O"
printf '%s\n' $R/{aes_hash,bytecode_machine,cpu,dataset,soft_aes,vm_interpreted,allocator,assembly_generator_x86,instruction,randomx,superscalar,vm_compiled,vm_interpreted_light,blake2_generator,instructions_portable,virtual_machine,vm_compiled_light,jit_compiler_x86}.cpp \
  $R/{argon2_ref,argon2_ssse3,argon2_avx2,argon2_core,reciprocal}.c $R/blake2/blake2b.c $H/src/monero_{templates.S,memory.c} | nice xargs -P 6 -I{} bash -c '
  o=$O/$(basename {}).o; [ $o -nt {} ] && exit 0
  case {} in *.cpp) $X -std=c++20 -O3 -w $I -c {} -o $o;; *) $C -O3 -w -D_GNU_SOURCE $I -c {} -o $o;; esac || exit 255'
rm -f $O/../librandomx.a; ar rcs $O/../librandomx.a $O/*.o
