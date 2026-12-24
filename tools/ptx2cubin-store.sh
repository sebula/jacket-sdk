#!/bin/bash
# ptx2cubin-store.sh IN_DIR OUT_DIR: machine code for a build's PTX, on Linux arm64 (no lxrun): each IN_DIR/<key>.ptx
# (with its options in <key>.args, saved by bin/nvcc's JACKET_PTX_EXPORT) becomes OUT_DIR/<key>.cubin, which a
# second build finds through JACKET_CUBIN_STORE. For build machines that can't run lxrun (GitHub's Mac runners).
# CUDA_PATH: NVIDIA's toolkit folder (nvJitLink.h and libnvJitLink.so.13). JOBS: parallel conversions.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd)
IN=${1:?usage: ptx2cubin-store.sh IN_DIR OUT_DIR}; OUT=${2:?usage: ptx2cubin-store.sh IN_DIR OUT_DIR}
: "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"
[ "$(uname -s)-$(uname -m)" = Linux-aarch64 ] || { echo "ptx2cubin-store.sh runs on Linux arm64"; exit 1; }
mkdir -p "$OUT"; T=$OUT/.ptx2cubin
# no source lines of NVIDIA's header in an error: clang's flag, or gcc's (Linux's cc)
NOCARET=-fno-caret-diagnostics; cc -fno-caret-diagnostics -x c -c /dev/null -o /dev/null 2>/dev/null || NOCARET=-fno-diagnostics-show-caret
cc -O2 $NOCARET -I"$CUDA_PATH/include" "$H/ptx2cubin.c" -o "$T" -L"$CUDA_PATH/lib" -l:libnvJitLink.so.13 \
  -Wl,-rpath,"$CUDA_PATH/lib"
export T OUT IN
one() {
  k=$(basename "$1" .ptx); [ -s "$OUT/$k.cubin" ] && return 0
  # shellcheck disable=SC2046
  "$T" $(cat "$IN/$k.args") "$1" "$OUT/$k.cubin.tmp" && mv "$OUT/$k.cubin.tmp" "$OUT/$k.cubin" || { echo "failed: $k ($(cat "$IN/$k.args"))"; return 1; }
}
export -f one
n=$(find "$IN" -name '*.ptx' | wc -l); echo "$n PTX files"
start=$(date +%s)
find "$IN" -name '*.ptx' -print0 | xargs -0 -n 1 -P "${JOBS:-$(nproc)}" bash -c 'one "$0"'
echo "$(find "$OUT" -name '*.cubin' | wc -l) of $n made in $(( $(date +%s) - start )) s"
rm -f "$T"
