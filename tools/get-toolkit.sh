#!/bin/bash
# get-toolkit.sh DIR [--all]: NVIDIA's CUDA toolkit for compiling with bin/nvcc: headers, libdevice and the Linux
# libraries whose names are linked against. Downloaded from NVIDIA's own packages on PyPI (Linux arm64) and unpacked into
# DIR; nothing is installed on the Mac. NVIDIA's licences apply to it (DIR/licences). Then: export CUDA_PATH=DIR
#   without --all: what CUDA C++ needs. --all adds cuBLAS, cuFFT, cuRAND, cuSOLVER, cuSPARSE, nvJPEG, CUPTI, cuDNN
#   (2 to 3 GB more), which PyTorch, llama.cpp and most frameworks use.
# Environment: PYTHON (default python3; needs pip).
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); PY=${PYTHON:-python3}
[ $# -ge 1 ] && [ "${1#-}" = "$1" ] || { sed -n '2,7s/^# \{0,1\}//p' "$0"; exit 1; }
D=$1; [ ! -e "$D" ] || { echo "$D is already there: give a new folder"; exit 1; }
"$PY" -m pip --version >/dev/null 2>&1 || { echo "$PY has no pip (set PYTHON to one that has)"; exit 1; }
mkdir -p "$(dirname "$D")"; T=$(mktemp -d "$(dirname "$D")/.toolkit.XXXXXX"); trap 'rm -rf "$T"' EXIT
# the list: core packages, then after the line "# --all" the rest
if [ "${2:-}" = --all ]; then cp "$H/toolkit.txt" "$T/list.txt"; else sed '/^# --all/,$d' "$H/toolkit.txt" > "$T/list.txt"; fi
P="--platform manylinux2014_aarch64"; for g in $(seq 17 28); do P="$P --platform manylinux_2_${g}_aarch64"; done
"$PY" -m pip download -q --no-deps --only-binary=:all: $P --python-version 3.12 -r "$T/list.txt" -d "$T/dl"
mkdir -p "$T/kit/include" "$T/kit/lib" "$T/kit/bin" "$T/kit/licences"
for w in "$T"/dl/*.whl; do
  n=$(basename "$w" | sed 's/-[0-9].*//'); mkdir "$T/one"; unzip -qo "$w" -d "$T/one"
  for d in "$T"/one/nvidia/*/; do cp -R "$d/." "$T/kit/"; done      # cu13 (the toolkit), cudnn: include and lib alike
  find "$T/one" -path '*.dist-info/*' -iname '*licen[cs]e*' -type f -exec cp {} "$T/kit/licences/$n.txt" \; ; rm -rf "$T/one"
done
sed -n 's/^nvidia-cuda-nvcc==\([0-9]*\.[0-9]*\.[0-9]*\).*/\1/p' "$H/toolkit.txt" > "$T/kit/.jacket-cuda-version"
mv "$T/kit" "$D"
echo "NVIDIA's CUDA toolkit $(cat "$D/.jacket-cuda-version") is in $D"
echo "export CUDA_PATH=$(cd "$D" && pwd)"
