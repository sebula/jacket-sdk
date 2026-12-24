#!/bin/bash
# run.sh: page-locked memory past the card's window, on the card. CUDA_PATH: NVIDIA's toolkit (tools/get-toolkit.sh)
set -euo pipefail
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
../../bin/nvcc -O2 pinned.cu -o "$O/pinned" -lcuda; "$O/pinned"; echo "pinned OK"
