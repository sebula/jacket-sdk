#!/bin/bash
# run.sh: a full card is usable again after its program ends, on the card. CUDA_PATH: NVIDIA's toolkit (tools/get-toolkit.sh)
set -euo pipefail
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
../../bin/nvcc -O2 full_card.cu -o "$O/full_card"; "$O/full_card"; echo "full_card OK"
