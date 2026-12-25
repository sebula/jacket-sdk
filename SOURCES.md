# Where everything comes from

The SDK has to know some of NVIDIA's names to connect a program to NVIDIA's libraries. This file lists them, with the
public source each one was checked against. A name with no public source doesn't go in.

## Rules

1. **Nothing of NVIDIA's is in this repository**: no headers, libraries, tools, firmware or text from them, in whole or in part.
2. **Nothing is made from NVIDIA's files**: we don't read their proprietary headers, or extract lists, constants or code from
   them, and we don't disassemble or decompile their software.
3. **Names, parameters and documented values** come from NVIDIA's public documentation or from open-source code. The code
   behind them is ours.
4. **NVIDIA's software is used as NVIDIA ships it**: the person building downloads the toolkit from NVIDIA's own packages, under NVIDIA's
   licence, and compiles against it. It stays unmodified and isn't passed on.
5. **It runs on NVIDIA's cards**, through NVIDIA's own libraries and driver. The SDK doesn't replace them or bring CUDA to
   other makers' GPUs.

## Checked

| Where | Names | Public source | Our code |
|---|---|---|---|
| `clang/dev_shim.h` | `__dp4a`, four forms | [CUDA Math API, Integer Intrinsics](https://docs.nvidia.com/cuda/cuda-math-api/cuda_math_api/group__CUDA__MATH__INTRINSIC__INT.html); [PTX ISA, dp4a](https://docs.nvidia.com/cuda/parallel-thread-execution/index.html#integer-arithmetic-instructions-dp4a) | one PTX instruction |
| `clang/atomics.h` | 15 `__nv_atomic_*` functions, 6 `__NV_ATOMIC_*` and 5 `__NV_THREAD_SCOPE_*` constants | [CUDA Programming Guide, Built-in Atomic Functions](https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/cpp-language-extensions.html#built-in-atomic-functions) | clang's own scoped atomics |
| `forward/fwd.c`, page-locked memory | `cudaHostAlloc`, `cudaMallocHost`, `cudaFreeHost`, `cudaHostRegister`, `cudaHostUnregister`, `cudaHostGetFlags`; `cuMemHostAlloc`, `cuMemAllocHost`, `cuMemFreeHost`, `cuMemHostRegister`, `cuMemHostUnregister`; the "mapped" flags (2) | [Runtime API](https://docs.nvidia.com/cuda/cuda-runtime-api/group__CUDART__MEMORY.html), [Driver API](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__MEM.html) | which requests get ordinary memory instead |
| `forward/fwd.c`, the card's generation | `cuInit`, `cuDeviceGetCount`, `cuDeviceGet`, `cuDeviceGetAttribute`; attributes 75 and 76 (compute capability) | [Driver API, devices](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__DEVICE.html), [types](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__TYPES.html) | picks the GPU code for the card |
| `forward/fwd.c`, functions looked up by name | `cuGetProcAddress`, `cudaGetDriverEntryPoint` (also `...ByVersion`), and that a driver name can end in a version such as `_v2` | [Driver API](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__DRIVER__ENTRY__POINT.html), [Runtime API](https://docs.nvidia.com/cuda/cuda-runtime-api/group__CUDART__DRIVER__ENTRY__POINT.html) | hands out callable Mac addresses |
| `forward/fwd.c`, errors | `cudaGetLastError`; `cudaGetErrorString`, `cudaGetErrorName`, `cuGetErrorString` ([error handling](https://docs.nvidia.com/cuda/cuda-runtime-api/group__CUDART__ERROR.html)); codes 2, 500, 801, 999 | [Runtime API, types](https://docs.nvidia.com/cuda/cuda-runtime-api/group__CUDART__TYPES.html), [Driver API, types](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__TYPES.html) | |
| `forward/fwd.c`, start-up | `__cudaRegisterFatBinary` and the record clang passes to it | LLVM's [CGCUDANV.cpp](https://github.com/llvm/llvm-project/blob/main/clang/lib/CodeGen/CGCUDANV.cpp) (Apache-2.0 with LLVM exceptions) | swaps in the GPU code for the card |
| `bin/jacket-cc`, options | nvcc's command line | [nvcc guide](https://docs.nvidia.com/cuda/cuda-compiler-driver-nvcc/index.html). Not there, from open-source build files: `-Xcudafe`, `--diag_suppress`, `-Xfatbin` (PyTorch's CMake files, BSD) | translates them for clang. Mac and clang options (`-framework`, `-rpath`, `-idirafter`, ...) are Apple's and LLVM's |
| `bin/jacket-cc`, macros | `__CUDACC_VER_*__`, `__CUDA_ARCH_LIST__`, `__NVCC__`; `CUDA_API_PER_THREAD_DEFAULT_STREAM` | [nvcc guide](https://docs.nvidia.com/cuda/cuda-compiler-driver-nvcc/index.html); [Runtime API, stream behaviour](https://docs.nvidia.com/cuda/cuda-runtime-api/stream-sync-behavior.html) | |
| `bin/jacket-cc`, verbose output | `NVVMIR_LIBRARY_DIR`, `SYSTEM_INCLUDES`, `LIBRARIES` and the lines around them | CMake's modules (BSD-3-Clause): `FindCUDAToolkit`, `CMakeCUDAFindToolkit`, `CMakeNVCCParseImplicitInfo` | CMake finds the toolkit in them |
| `bin/jacket-cc`, library names | `cudart`, `cuda`, `cublas`, `cublasLt`, `cufft`, `cufftw`, `curand`, `cusolver`, `cusparse`, `nvrtc`, `nvJitLink`, `cupti`, `nvToolsExt`, `nvjpeg`, `culibos`, `cudadevrt` | [CUDA licence](https://docs.nvidia.com/cuda/eula/index.html), Attachment A | leaves them out of the link and adds forwarding stubs |
| | `nvidia-ml`, `cudnn`, `cusparseLt`, `cudss`, `nccl` | public docs of [NVML](https://docs.nvidia.com/deploy/nvml-api/index.html), [cuDNN](https://docs.nvidia.com/deeplearning/cudnn/latest/index.html), [cuSPARSELt](https://docs.nvidia.com/cuda/cusparselt/index.html), [cuDSS](https://docs.nvidia.com/cuda/cudss/index.html), [NCCL](https://docs.nvidia.com/deeplearning/nccl/user-guide/docs/index.html); PyTorch's build files | |
| `bin/jacket-cc`, an empty file | the file name `curand_mtgp32_kernel.h` | LLVM's `__clang_cuda_runtime_wrapper.h` (Apache-2.0 with LLVM exceptions), which always includes it | made empty at build time, for toolkits without cuRAND |
| `tools/ptx2cubin.c` | nvJitLink's functions and the options `-arch=`, `-O`, `-maxrregcount=` | [nvJitLink](https://docs.nvidia.com/cuda/nvjitlink/index.html) | calls NVIDIA's library to turn PTX into machine code |

The SDK has no CUDA header of its own: programs, the examples and the tests compile against NVIDIA's, from the toolkit
the user downloads.

All other CUDA names come from the program being built: `forward/stubgen.sh` reads them from its own compiled files.

Checked on 2026-12-24.

## NVIDIA's licence, clause by clause

Our reading of the [CUDA Toolkit licence](https://docs.nvidia.com/cuda/eula/index.html) (its page of 2026-12-03, read on 2026-12-24)
against what the SDK does. The clauses are in our words; theirs count.

| Clause | It asks | The SDK |
|---|---|---|
| 1.1.1, 1.2(2) | No copying, changing or passing on of the toolkit, except where allowed | Holds none of it. `tools/get-toolkit.sh` has each user download it from NVIDIA's own packages |
| 1.2(1) | No reverse engineering, no removing notices | Built from public docs and open source only (rules 2 and 3). The downloaded files keep their licences |
| 1.2(3) | Don't suggest NVIDIA endorses it | The README says it doesn't |
| 1.2(4) | No getting around security, encryption or authentication | Does nothing of the kind |
| 1.2(5) | Don't bring the toolkit under an open-source licence | The SDK's MIT licence covers our files only, and none of NVIDIA's are among them |
| 1.2(8) | No reverse engineering of compiled output to move it to other makers' hardware | Compiles from the program's source, for NVIDIA's GPUs only |
| 2.1 | Applications only for systems with NVIDIA GPUs | Programs need an NVIDIA GPU to run their GPU code |

What the licence doesn't settle: it neither mentions nor forbids calling NVIDIA's Linux libraries from a Mac program. We read
that as ordinary use, since the libraries run unmodified on an NVIDIA GPU. NVIDIA hasn't confirmed this.

**If you publish what you build:** your GPU code can contain parts of NVIDIA's math library (`libdevice`). The licence lists that
file as distributable inside an application, under the conditions of 1.1.2. Read those before you publish. NVIDIA's other
libraries stay out of your package: Jacket loads them on the user's Mac.

## What this is not

It's a record of how we work, not legal advice, and NVIDIA has not reviewed or approved it. If you use NVIDIA's software, its licence
applies to you: read it (`tools/get-toolkit.sh` puts it in the toolkit's `licences/`). If you think something here
doesn't belong, open an issue and we'll look at it at once.
