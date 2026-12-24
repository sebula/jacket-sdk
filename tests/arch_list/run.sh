#!/bin/bash
# run.sh [--build-only]: builds the three files for 8.6 and 12.0 into one program, then runs it (needs Jacket and a card). CUDA_PATH: the toolkit.
# jacket-cc itself fails when a kernel's name differs between the Mac side and any generation's GPU code.
set -e
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; K=$(cd ../.. && pwd); O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
for f in a b c assert; do "$K/bin/jacket-cc" -gencode=arch=compute_86,code=sm_86 -gencode=arch=compute_120,code=sm_120 \
  -O2 -c $f.cu -o "$O/$f.o"; done
for d in "" -DBAD -DBAD2; do "$K/bin/jacket-cc" -gencode=arch=compute_86,code=sm_86 -gencode=arch=compute_120,code=sm_120 \
  -O2 $d -c names.cu -o "$O/n.o"; done
for x in "" "-Xcompiler -fclang-abi-compat=17" "-Xcompiler -fclang-abi-compat=17,-O1"; do "$K/bin/jacket-cc" -gencode=arch=compute_86,code=sm_86 \
  -gencode=arch=compute_120,code=sm_120 -std=c++20 -O2 $x -c mangling.cu -o "$O/n.o"; done
# and the check itself: a copy of the compiler without the fix must refuse
mkdir -p "$O/k/bin"; for d in clang forward tools lib; do ln -s "$K/$d" "$O/k/$d"; done
sed 's/flags += \["-U__CUDA_ARCH_LIST__".*/pass/' "$K/bin/jacket-cc" > "$O/k/bin/jacket-cc"; chmod +x "$O/k/bin/jacket-cc"
for d in -DBAD -DBAD2; do "$O/k/bin/jacket-cc" -gencode=arch=compute_86,code=sm_86 -gencode=arch=compute_120,code=sm_120 \
  -O2 $d -c names.cu -o "$O/n.o" 2>/dev/null && { echo "the name check let $d through"; exit 1; }; done
[ "$1" = --build-only ] && { echo "arch_list builds"; exit 0; }
bash "$K/forward/link.sh" "$O/fwd.o" '^_*cuda' libcudart.so.13 "$O"/{a,b,c}.o >/dev/null
bash "$K/forward/link.sh" "$O/fwd2.o" '^_*cuda' libcudart.so.13 "$O/assert.o" >/dev/null
link() { "${LLVM:-/opt/homebrew/opt/llvm/bin}/clang++" "$@" -L"$K/lib" -ljacket-forward -Wl,-rpath,"$HOME/Library/Application Support/Jacket/runtime"; }
link "$O"/{a,b,c,fwd}.o -o "$O/t"; link "$O"/{assert,fwd2}.o -o "$O/as"
as=$("$O/as" 2>/dev/null); echo "$as"; grep -q "holds: 7 no error" <<< "$as"; grep -q "fails: stopped" <<< "$as"
out=$("$O/t"); echo "$out"
[ "$(grep -c 'no error' <<< "$out")" = 5 ] && ! grep -q "WRONG\|not found\|invalid" <<< "$out" && echo "arch_list OK"
