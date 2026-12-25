#!/bin/bash
# run.sh: what a program gets when there is no card (needs none; a runtime folder without lxrun stands for it).
# It tests this checkout's forwarder, not the installed Jacket's.
# CUDA_PATH: NVIDIA's toolkit (tools/get-toolkit.sh)
set -euo pipefail
cd "$(dirname "$0")"; : "${CUDA_PATH:?set CUDA_PATH to the toolkit folder}"; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
../../bin/nvcc -O2 no_card.cu -o "$O/no_card" -lcuda; DYLD_LIBRARY_PATH=$PWD/../../lib JACKET_LXRUN=/nonexistent/lxrun "$O/no_card"; echo "no_card OK"
