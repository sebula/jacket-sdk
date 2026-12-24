/* atomics.h: nvcc's atomic built-ins, which clang lacks. Names, arguments and the default scope as in NVIDIA's public CUDA Programming Guide,
   "Built-in Atomic Functions" (docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/cpp-language-extensions.html);
   each is clang's own scoped atomic, which compiles to the same PTX (ld.relaxed.gpu, atom.acq_rel.cta, ...). Orders take
   clang's own values; a cluster scope widens to the device scope, which is always correct. In both passes: the Mac's reads kernels too.
   Not here yet: the forms that return nothing (__nv_atomic_add ...) and __nv_atomic_thread_fence. */
#pragma once
#if defined(__CUDA__) && !defined(__NV_ATOMIC_RELAXED)
#define __NV_ATOMIC_RELAXED __ATOMIC_RELAXED
#define __NV_ATOMIC_CONSUME __ATOMIC_CONSUME
#define __NV_ATOMIC_ACQUIRE __ATOMIC_ACQUIRE
#define __NV_ATOMIC_RELEASE __ATOMIC_RELEASE
#define __NV_ATOMIC_ACQ_REL __ATOMIC_ACQ_REL
#define __NV_ATOMIC_SEQ_CST __ATOMIC_SEQ_CST
#define __NV_THREAD_SCOPE_THREAD  __MEMORY_SCOPE_SINGLE
#define __NV_THREAD_SCOPE_BLOCK   __MEMORY_SCOPE_WRKGRP
#define __NV_THREAD_SCOPE_CLUSTER __MEMORY_SCOPE_DEVICE
#define __NV_THREAD_SCOPE_DEVICE  __MEMORY_SCOPE_DEVICE
#define __NV_THREAD_SCOPE_SYSTEM  __MEMORY_SCOPE_SYSTEM
#define __jk_nv_scope(...) __jk_nv_scope_(__VA_ARGS__ __VA_OPT__(,) __MEMORY_SCOPE_SYSTEM)
#define __jk_nv_scope_(s, ...) s
/* the scope argument is optional (system by default) */
#define __nv_atomic_load_n(p, o, ...)          __scoped_atomic_load_n(p, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_load(p, r, o, ...)         __scoped_atomic_load(p, r, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_store_n(p, v, o, ...)      __scoped_atomic_store_n(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_store(p, v, o, ...)        __scoped_atomic_store(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_exchange_n(p, v, o, ...)   __scoped_atomic_exchange_n(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_exchange(p, v, r, o, ...)  __scoped_atomic_exchange(p, v, r, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_compare_exchange_n(p, e, d, w, so, fo, ...) \
    __scoped_atomic_compare_exchange_n(p, e, d, w, so, fo, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_compare_exchange(p, e, d, w, so, fo, ...) \
    __scoped_atomic_compare_exchange(p, e, d, w, so, fo, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_add(p, v, o, ...)    __scoped_atomic_fetch_add(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_sub(p, v, o, ...)    __scoped_atomic_fetch_sub(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_and(p, v, o, ...)    __scoped_atomic_fetch_and(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_or(p, v, o, ...)     __scoped_atomic_fetch_or(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_xor(p, v, o, ...)    __scoped_atomic_fetch_xor(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_min(p, v, o, ...)    __scoped_atomic_fetch_min(p, v, o, __jk_nv_scope(__VA_ARGS__))
#define __nv_atomic_fetch_max(p, v, o, ...)    __scoped_atomic_fetch_max(p, v, o, __jk_nv_scope(__VA_ARGS__))
#endif
