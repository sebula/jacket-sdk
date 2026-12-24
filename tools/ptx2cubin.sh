#!/bin/bash
# ptx2cubin.sh -arch=sm_NN [options] IN.ptx OUT.cubin: PTX to the card's machine code ahead of time, with NVIDIA's
# nvJitLink, run by Jacket's lxrun (no card needed). Builds tools/ptx2cubin.c once (a Linux arm64 program).
# Environment: JACKET_LXRUN (lxrun), JACKET_ROOT (its Linux root, with libnvJitLink.so.13 in its library folder),
# CUDA_PATH (the toolkit folder: nvJitLink.h and the library to link against), LLVM, LLD.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd)
: "${JACKET_LXRUN:?}" "${JACKET_ROOT:?}" "${CUDA_PATH:?}"
B=${PTX2CUBIN_DIR:-$HOME/Library/Caches/Jacket/tools}; T=$B/ptx2cubin
if [ ! -x "$T" ] || [ "$H/ptx2cubin.c" -nt "$T" ]; then
  mkdir -p "$B"
  LLVM=${LLVM:-/opt/homebrew/opt/llvm/bin}; LLD=${LLD:-$(ls -d /opt/homebrew/opt/lld*/bin 2>/dev/null | tail -1)}
  [ -x "$LLD/ld.lld" ] || { echo "ptx2cubin: no ld.lld: brew install lld (or set LLD to its bin folder)" >&2; exit 1; }
  # no Linux headers or start files: tools/linux/ has the few this needs, and Jacket's root the C library itself
  "$LLVM/clang" --target=aarch64-linux-gnu --sysroot="$JACKET_ROOT" -fuse-ld="$LLD/ld.lld" -fPIE -pie -O2 -ffreestanding -nostdlib \
    -fno-caret-diagnostics -isystem "$H/linux" -I"$CUDA_PATH/include" "$H/linux/start.c" "$H/ptx2cubin.c" -o "$T.new.$$" \
    -Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1 -Wl,--allow-shlib-undefined \
    "$CUDA_PATH/lib/libnvJitLink.so.13" "$JACKET_ROOT/usr/lib/aarch64-linux-gnu/libc.so.6"
  mv "$T.new.$$" "$T"
fi
LXRUN_NOCARD=1 LXRUN_ROOT="$JACKET_ROOT" exec "$JACKET_LXRUN" "$JACKET_ROOT/usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1" "$T" "$@"
