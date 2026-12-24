/* arch_list: the list of GPU generations must be the same in every pass (jacket-cc), as it is part of CCCL's kernel names.
   Built for two generations. On a card every line says "no error". run.sh builds and runs it. */
#pragma once
template <int...> struct ArchList {};   /* as CCCL: the generations are part of the kernels' names */
namespace shared { namespace detail {
template <typename L, typename T> __global__ void Named(T *p, T v) { p[0] = v; }
template <typename T> __global__ void EmptyKernel() {}
template <typename T> __global__ void Fill(T *p, T v, int n) { for (int i = 0; i < n; i++) p[i] = v; }
} }
inline const char *attrs() { cudaFuncAttributes a; return cudaGetErrorString(cudaFuncGetAttributes(&a, reinterpret_cast<const void *>(shared::detail::EmptyKernel<void>))); }
template <int N> const char *run(const char *w) {
  float *p; cudaMalloc((void **)&p, 64); shared::detail::Fill<float><<<1, 1>>>(p, (float)N, 16); cudaError_t e = cudaGetLastError();
  shared::detail::Named<ArchList<__CUDA_ARCH_LIST__>, float><<<1, 1>>>(p, (float)N); cudaError_t e2 = cudaGetLastError(); printf("%s: named launch %s\n", w, cudaGetErrorString(e2));
  float h[16] = {0}; cudaMemcpy(h, p, 64, cudaMemcpyDeviceToHost); cudaFree(p);
  printf("%s: attributes %s; launch %s, %s\n", w, attrs(), cudaGetErrorString(e), h[15] == N ? "right" : "WRONG"); return w; }
void b(); void c();
