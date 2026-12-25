# Jacket SDK

Build CUDA programs and frameworks for Apple silicon Macs. They run on an NVIDIA eGPU with
[Jacket](https://sebula.com/jacket), as ordinary Mac programs: no virtual machine, no special signing.

`bin/nvcc` takes nvcc's command line and is built on LLVM's clang, so most projects build with the CMake or
Makefile they already have. The SDK is not a CUDA implementation: a program built with it calls NVIDIA's own
libraries, unmodified, which Jacket runs on the user's Mac.

**You need** an Apple silicon Mac with Xcode's command line tools, and LLVM with its linker:

```bash
brew install llvm lld
```

Building needs neither Jacket nor a card. Running does: Jacket 0.2.0 or later (its free part is enough), with its
CUDA libraries installed and the GPU started.

## Your first program

```bash
git clone https://github.com/sebula/jacket-sdk && cd jacket-sdk
tools/get-toolkit.sh ~/cuda-toolkit          # CUDA C++; add --all for cuBLAS, cuDNN, cuFFT and the others
export CUDA_PATH=~/cuda-toolkit
make                       # the examples
./out/driver_add           # a kernel on the card
```

`get-toolkit.sh` downloads NVIDIA's toolkit from NVIDIA's packages on PyPI into a folder (0.5 GB, 3.1 GB with `--all`) and
installs nothing. NVIDIA's licences apply to it (in its `licences/`). Your own code:

```bash
bin/nvcc -O2 vector_add.cu -o vector_add
./vector_add
```

## Build a framework

Get the toolkit with `--all`, then point the build at `bin/nvcc`.

**CMake**

```bash
cmake -B build -DCMAKE_CUDA_COMPILER=$PWD/bin/nvcc -DCMAKE_CUDA_ARCHITECTURES="86;89;120"
cmake --build build
```

**Makefiles and setup.py**: put the SDK's `bin` first in `PATH`, or set the project's own variable for nvcc.

**What you may have to change in a project**

- Checks such as `if(APPLE)` or `sys.platform == "darwin"` that switch CUDA off.
- Library names loaded at run time (`dlopen("libcuda.so.1")`): link the library instead, and the SDK forwards it.
- Things clang rejects and nvcc accepts, as with any clang CUDA build.

**Machine code or PTX.** By default a program carries PTX, which NVIDIA's driver compiles when the program first runs;
for a large framework that takes a while. With Jacket installed on the build Mac, the SDK makes machine code ahead of time
with NVIDIA's nvJitLink (no card needed):

```bash
export JACKET_LXRUN="$HOME/Library/Application Support/Jacket/runtime/lxrun"
export JACKET_ROOT="$HOME/Library/Application Support/Jacket/runtime/root"
```

Build machines that can't run Jacket, such as GitHub's Mac runners, can take machine code made on Linux arm64:
see `tools/ptx2cubin-store.sh`.

**Give it to others.** Set `JACKET_CC_SDK_RPATH=0` for the build, so that what you ship looks for Jacket and not for your
checkout. Your users need Jacket, with **Settings › Mac programs › Allow…** clicked once, so that programs find it. Don't ship NVIDIA's headers or libraries:
Jacket downloads what programs need from NVIDIA.

**Working examples**: [jacket-torch](https://github.com/sebula/jacket-torch) (PyTorch, torchvision, bitsandbytes,
Triton) and [jacket-llama.cpp](https://github.com/sebula/jacket-llama.cpp), with their build scripts and patches.

## Good to know

- Card generations: `-arch`, `-gencode` or CMake's `CUDA_ARCHITECTURES`; by default RTX 30, 40 and 50 (sm_80 to sm_120), and
  PTX for later ones. The right one is chosen when the program starts.
- Not supported yet: relocatable device code (`-rdc`), `.ptx` and `.cubin` files as inputs, managed memory
  (`cudaMallocManaged`).
- `JACKET_CC_VERBOSE=1` shows what the compiler driver does; `JACKET_TRACE=1` prints each call a program makes.

## What's in here

- `bin/jacket-cc`, also as `bin/nvcc`: the compiler driver. Its settings are at the top of the file.
- `forward/`: what your program links: a stub for each NVIDIA function it imports, and the forwarder they call, which passes the
  call, arguments as they are, to the function of the same name in NVIDIA's library.
- `clang/`: what clang needs on the Mac to compile against NVIDIA's headers ([more](clang/README.md)).
- `examples/`: small programs for the driver and runtime APIs.
- `tools/`: the toolkit download, and machine code ahead of time.
- `tests/`: `arch_list/run.sh` for the compiler driver, `builtins/run.sh` for what clang lacks, `pinned/run.sh` for page-locked memory past the card's window, `graphs/run.sh` for task graphs and memory pools, `no_card/run.sh` for what a program gets without a card, `llama.cpp.sh` builds llama.cpp unchanged.

## NVIDIA's software and licences

We built the SDK so that it stays within what NVIDIA's licences allow, and wrote down how:

- Nothing of NVIDIA's is in it: no headers, libraries, tools or text, and nothing generated from them.
- Every NVIDIA name it uses is checked against NVIDIA's public documentation or open-source code. [SOURCES.md](SOURCES.md)
  lists each one with its source, and goes through NVIDIA's licence clause by clause.
- You download NVIDIA's toolkit from NVIDIA, under NVIDIA's licence. It's used unmodified, and programs run on NVIDIA's
  cards with NVIDIA's own libraries.

This isn't legal advice, and NVIDIA hasn't reviewed the SDK. NVIDIA's licence applies to what you download and to what you
do with it.

## Contributing

Issues and pull requests are welcome. One rule matters most: nothing here may come from NVIDIA's proprietary files. Don't copy from
NVIDIA's headers or libraries, or generate code or lists from them. An NVIDIA name the SDK needs comes from NVIDIA's public
documentation or an open-source program, and goes into `SOURCES.md` with its source. `CLAUDE.md` has the same rules for coding agents.

## Licence

MIT, see [LICENSE](LICENSE). It covers the SDK, not Jacket. NVIDIA's software is not part of the SDK; it is
used under NVIDIA's own licence on your Mac.

NVIDIA and CUDA are trademarks of NVIDIA Corporation. The SDK is not made or endorsed by NVIDIA.
