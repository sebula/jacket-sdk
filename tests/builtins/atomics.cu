// atomics.cu: the __nv_atomic_* functions (clang/dev_shim.h): 4096 threads on the same few numbers, sums checked
#include <cstdio>
#include <cuda_runtime.h>
enum { N = 4096 };
__global__ void k(int *v, unsigned long long *big, float *f, int *seen) {
  int i = blockIdx.x * blockDim.x + threadIdx.x;
  __nv_atomic_fetch_add(&v[0], 1, __NV_ATOMIC_RELAXED);                          // no scope: system
  __nv_atomic_fetch_sub(&v[1], 2, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_DEVICE);
  __nv_atomic_fetch_max(&v[2], i, __NV_ATOMIC_ACQ_REL, __NV_THREAD_SCOPE_DEVICE);
  __nv_atomic_fetch_min(&v[3], -i, __NV_ATOMIC_SEQ_CST, __NV_THREAD_SCOPE_SYSTEM);
  __nv_atomic_fetch_or(&v[4], 1 << i % 31, __NV_ATOMIC_RELEASE, __NV_THREAD_SCOPE_DEVICE);
  __nv_atomic_fetch_and(&v[5], ~(1 << i % 31), __NV_ATOMIC_ACQUIRE, __NV_THREAD_SCOPE_DEVICE);
  __nv_atomic_fetch_xor(&v[6], i, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_DEVICE);
  __nv_atomic_fetch_add(&big[0], 1ull << 33, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_DEVICE);
  __nv_atomic_fetch_add(f, 0.5f, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_DEVICE);
  int e, d; __nv_atomic_load(&v[7], &e, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_DEVICE);   // an addition made of compare-exchange
  do d = e + 3; while (!__nv_atomic_compare_exchange(&v[7], &e, &d, false, __NV_ATOMIC_ACQ_REL, __NV_ATOMIC_ACQUIRE, __NV_THREAD_SCOPE_DEVICE));
  e = __nv_atomic_load_n(&v[8], __NV_ATOMIC_ACQUIRE, __NV_THREAD_SCOPE_DEVICE);
  while (!__nv_atomic_compare_exchange_n(&v[8], &e, e + 5, true, __NV_ATOMIC_RELAXED, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_DEVICE)) ;
  seen[__nv_atomic_exchange_n(&v[9], i + 1, __NV_ATOMIC_ACQ_REL, __NV_THREAD_SCOPE_DEVICE)]++;    // each value comes out once
  int in = i + 1, out; __nv_atomic_exchange(&v[10], &in, &out, __NV_ATOMIC_ACQ_REL, __NV_THREAD_SCOPE_DEVICE); seen[N + 1 + out]++;
  __nv_atomic_store_n(&seen[2 * N + 2 + i], i, __NV_ATOMIC_RELEASE, __NV_THREAD_SCOPE_BLOCK);
  __nv_atomic_store(&seen[3 * N + 2 + i], &in, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_THREAD);
#if __CUDA_ARCH__ >= 900
  __nv_atomic_fetch_add(&v[11], 1, __NV_ATOMIC_RELAXED, __NV_THREAD_SCOPE_CLUSTER);
#else
  __nv_atomic_fetch_add(&v[11], 1, __NV_ATOMIC_CONSUME, __NV_THREAD_SCOPE_DEVICE);
#endif
}
static int bad; static void is(const char *n, double got, double want) { if (got != want) { bad++; printf("%s: %g, not %g\n", n, got, want); } }
int main() {
  static int h[12] = { 0, 0, -1, 1, 0, 0x7fffffff }, s[4 * N + 2]; int *v, *seen; unsigned long long *big, b; float *f, g;
  cudaMalloc(&v, sizeof h); cudaMalloc(&seen, sizeof s); cudaMalloc(&big, 8); cudaMalloc(&f, 4);
  cudaMemcpy(v, h, sizeof h, cudaMemcpyHostToDevice); cudaMemset(seen, 0, sizeof s); cudaMemset(big, 0, 8); cudaMemset(f, 0, 4);
  k<<<N / 128, 128>>>(v, big, f, seen);
  cudaMemcpy(h, v, sizeof h, cudaMemcpyDeviceToHost); cudaMemcpy(s, seen, sizeof s, cudaMemcpyDeviceToHost);
  cudaMemcpy(&b, big, 8, cudaMemcpyDeviceToHost); cudaMemcpy(&g, f, 4, cudaMemcpyDeviceToHost);
  int x = 0; for (int i = 0; i < N; i++) x ^= i;
  is("add", h[0], N); is("sub", h[1], -2 * N); is("max", h[2], N - 1); is("min", h[3], 1 - N); is("or", h[4], 0x7fffffff); is("and", h[5], 0);
  is("xor", h[6], x); is("compare_exchange", h[7], 3 * N); is("compare_exchange_n", h[8], 5 * N); is("cluster", h[11], N);
  is("add, 64 bits", (double)b, (double)N * (1ull << 33)); is("add, float", g, N / 2);
  s[h[9]]++; s[N + 1 + h[10]]++;                       // the last value is still in place
  int once = 0, st = 0; for (int i = 0; i < 2 * N + 2; i++) once += s[i] == 1; for (int i = 0; i < N; i++) st += s[2 * N + 2 + i] == i && s[3 * N + 2 + i] == i + 1;
  is("exchange", once, 2 * N + 2); is("store", st, N);
  cudaError_t e = cudaGetLastError(); printf("atomics: %s, %d wrong\n", cudaGetErrorString(e), bad); return bad || e;
}
