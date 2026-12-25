#!/bin/bash
# run.sh: calls from many threads, callbacks and memory used again, on the card. CUDA_PATH: NVIDIA's toolkit (tools/get-toolkit.sh)
set -euo pipefail
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
../../bin/nvcc -O2 calls.cu -o "$O/calls"; "$O/calls" "${1:-20}"; echo "calls OK"
