/* dev_shim.h: forced into device compiles: what programs use that nvcc has built in and clang doesn't. */
#pragma once
/* assert() in device code: as in mac_shim.h, which only the Mac side's compile gets */
#if defined(__APPLE__) && defined(__CUDA_ARCH__)
#include <assert.h>
__attribute__((device)) static inline void __assert_rtn(const char *, const char *, int, const char *) { __builtin_trap(); }
#endif
/* __dp4a: four products of 8-bit numbers, added to c. The four forms of NVIDIA's public CUDA Math API ("Integer Intrinsics",
   docs.nvidia.com/cuda/cuda-math-api), each PTX's dp4a instruction (PTX ISA, "dp4a": sm_61 and later). The program's
   calls come here; the toolkit's headers are read first, so that theirs keep the name's own meaning. */
#if defined(__CUDA_ARCH__) && __has_include(<cuda_runtime.h>)
#include <cuda_runtime.h>
__attribute__((device)) static inline int jk_dp4a(int a, int b, int c) {
    int r; asm("dp4a.s32.s32 %0, %1, %2, %3;" : "=r"(r) : "r"(a), "r"(b), "r"(c)); return r;
}
__attribute__((device)) static inline unsigned jk_dp4a(unsigned a, unsigned b, unsigned c) {
    unsigned r; asm("dp4a.u32.u32 %0, %1, %2, %3;" : "=r"(r) : "r"(a), "r"(b), "r"(c)); return r;
}
__attribute__((device)) static inline int jk_dp4a(char4 a, char4 b, int c) {
    int x, y; __builtin_memcpy(&x, &a, 4); __builtin_memcpy(&y, &b, 4); return jk_dp4a(x, y, c);
}
__attribute__((device)) static inline unsigned jk_dp4a(uchar4 a, uchar4 b, unsigned c) {
    unsigned x, y; __builtin_memcpy(&x, &a, 4); __builtin_memcpy(&y, &b, 4); return jk_dp4a(x, y, c);
}
#define __dp4a jk_dp4a
#endif
#include "atomics.h"
