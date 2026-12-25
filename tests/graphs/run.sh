#!/bin/bash
# run.sh: task graphs and memory pools, on the card. CUDA_PATH: NVIDIA's toolkit (tools/get-toolkit.sh)
set -euo pipefail
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
../../bin/nvcc -O2 graphs.cu -o "$O/graphs"; "$O/graphs"; echo "graphs OK"
