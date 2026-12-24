# clang on the Mac with NVIDIA's CUDA headers

What LLVM's clang needs to compile CUDA code on macOS against the toolkit's own headers (downloaded from NVIDIA
onto your Mac; not part of the SDK). Pass `-I` to this folder, and force the two shims in:

- `mac_shim.h` (host side, `-include`): what macOS lacks or spells differently: `sem_timedwait` (CCCL's pthread
  code), a device-side `__assert_rtn` (macOS's `assert`, as clang gives Linux's `__assert_fail` one).
  Compile the host side without `NDEBUG`: CCCL redeclares `__assert_rtn` with the wrong arguments under it.
- `dev_shim.h` (device side, `-include`): `__dp4a`, which clang lacks, on PTX's `dp4a` instruction.
- `atomics.h` (both sides, from the shims): nvcc's `__nv_atomic_*` functions, on clang's own scoped atomics.

Clang also wants a `bin/` folder inside the toolkit folder (`--cuda-path`), even an empty one, and picks the old
launch API from the macOS SDK version unless the host side gets `-Xclang -target-sdk-version=12.8`.
