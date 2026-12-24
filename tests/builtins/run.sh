#!/bin/bash
# run.sh: what nvcc has built in and clang/dev_shim.h supplies, on the card. CUDA_PATH: NVIDIA's toolkit (tools/get-toolkit.sh)
set -euo pipefail
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
for t in dp4a atomics; do ../../bin/nvcc -O2 $t.cu -o "$O/$t"; "$O/$t"; done; echo "builtins OK"
