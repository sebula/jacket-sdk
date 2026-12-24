# Guidance for AI contributors

The Jacket SDK (github.com/sebula/jacket-sdk, MIT licence): build CUDA programs for Apple silicon Macs with
LLVM's clang. They run on an NVIDIA eGPU through Jacket's core (not open source), which
loads NVIDIA's own unmodified Linux libraries on the user's Mac. Anyone may use the SDK to build arm64 macOS CUDA
code.

- No CUDA headers here, not even our own: examples and tests compile against NVIDIA's, from the toolkit the user downloads.
- `bin/jacket-cc` (also `bin/nvcc`): the compiler driver, nvcc's command line on clang. Python (a build tool).
- `forward/`: the program side of the pass-through. Each program or library links stubs for the names it imports
  (stubgen.sh) and calls `libjacket-forward.dylib` (fwd.c), one per process; each call goes, registers
  unchanged, to the function of that name in NVIDIA's library, run by the core's lxrun. `split.h`, `lxcall.h` and
  `images.h` are shared with the core: change them in step with it.
- `examples/`: built by `make`; running them needs Jacket and a card.

## NVIDIA's files: never read (most important rule)

- Never open, read, print, grep, diff or parse NVIDIA's proprietary files: the CUDA toolkit's headers
  (`cuda.h`, `cuda_runtime_api.h`, `crt/*`, cuBLAS/cuFFT/... headers), its libraries and tools, the driver
  package, firmware. Not with cat/sed/grep/head/strings/nm/otool/objdump or any script, not "just one line".
- Never make anything from them: setup and build scripts only download them from NVIDIA onto the user's Mac and
  hand them to the compiler; no name lists, constants, stubs or code generated from their contents.
- Only NVIDIA code under an open-source licence may be read, after checking its licence file first: CCCL
  (Apache-2.0 with LLVM exceptions), CUTLASS (BSD-3-Clause), and others only once their licence is checked.
- API knowledge comes from NVIDIA's public documentation web pages and from open-source programs that call the
  APIs. The names the SDK uses are written by hand from those (`SOURCES.md`). If something needed isn't there, stop and
  ask the owner.
- Compile errors that point into an NVIDIA header: build with `-fno-caret-diagnostics` so its lines aren't
  printed, and work from the message and public docs.
- Never look at preprocessor output (`-E`, `-dM`, `-save-temps`) of code that includes NVIDIA's headers: it
  holds their text. Check what a compiler defines by compiling a test that prints it, never by preprocessing.
- Every NVIDIA name used here goes into `SOURCES.md` with the public page or open-source code it was checked against. No source: it
  doesn't go in.
- Nothing of NVIDIA's is committed or shipped here. Nothing from Jacket's core either, unless the owner moves it here.

## Other rules

- MIT licence for everything here. Third-party code keeps its own licence, noted; no noncommercial licences.
- No "CUDA" or "PyTorch" in product or library names; wording is "CUDA runs here".
- Builds on GitHub's macOS runners without Jacket or a card; tests that need the card run on the owner's Mac.
- Python only for builds and tests.
- Commit to `main`. Push only after the owner has seen the change.
