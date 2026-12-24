#!/bin/bash
# llama.cpp.sh [WORK_DIR]: builds llama.cpp, unchanged, with its own CMake and the SDK's bin/nvcc: a test that the
# driver handles a real CUDA project. Clones a pinned commit into WORK_DIR (default out/tests); prints the build's
# llama-simple path. Running it needs Jacket and a card (the core's make check-apps does that).
# CUDA_PATH: NVIDIA's toolkit folder. JACKET_LXRUN and JACKET_ROOT: machine code (else PTX only).
set -euo pipefail
H=$(cd "$(dirname "$0")/.." && pwd)
REPO=https://github.com/ggml-org/llama.cpp
PIN=b8d32bd4fb5af838843a6616776b9a44dc3ac0b3
W=${1:-$H/out/tests}; S=$W/llama.cpp; B=$S/build-jacket
: "${CUDA_PATH:?set CUDA_PATH to the NVIDIA toolkit folder}"
if [ ! -d "$S/.git" ]; then mkdir -p "$W"; git clone -q "$REPO" "$S"; fi
git -C "$S" fetch -q origin "$PIN" 2>/dev/null || true
git -C "$S" checkout -q "$PIN"
cmake -S "$S" -B "$B" -G Ninja -DGGML_CUDA=ON -DCMAKE_CUDA_COMPILER="$H/bin/nvcc" -DBUILD_SHARED_LIBS=ON \
  -DGGML_BACKEND_DL=ON -DGGML_METAL=OFF -DGGML_BLAS=OFF -DGGML_CPU_ALL_VARIANTS=OFF -DLLAMA_CURL=OFF \
  -DLLAMA_OPENSSL=OFF > "$W/llama.cpp-cmake.log" 2>&1 || { tail -20 "$W/llama.cpp-cmake.log" >&2; exit 1; }
cmake --build "$B" -j "${JOBS:-$(sysctl -n hw.ncpu)}" --target llama-simple ggml-cuda > "$W/llama.cpp-build.log" 2>&1 ||
  { grep -E "error|FAILED" "$W/llama.cpp-build.log" | head -20 >&2; exit 1; }
echo "$B/bin/llama-simple"
