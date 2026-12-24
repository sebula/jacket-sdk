/* mangling: kernels whose names differ between clang ABI versions: template arguments that are functions, auto, packs,
   templates; requires-clauses, concepts, lambdas. Both sides must agree, with and without -fclang-abi-compat=17 for the Mac side. */
#include <cuda_runtime.h>
template <typename T> using fn_t = void (*)(const int *, T *);
template <typename T> static __device__ void deq(const int *a, T *b) { *b = (T)*a; }
template <typename T, fn_t<T> F> static __global__ void kfn(const int *a, T *b) { F(a, b); }
template <typename T> __global__ void krq(T *b) requires (sizeof(T) == 4) { *b = 1; }
template <auto V> __global__ void kau(int *b) { *b = (int)V; }
template <template <typename> class X> __global__ void ktt(int *b) { *b = sizeof(X<int>); }
template <typename T> struct Bx { T a; };
template <typename T, T... Vs> __global__ void kpk(T *b) { *b = (Vs + ...); }
template <typename T> concept Four = sizeof(T) == 4;
template <Four T> __global__ void kco(T *b) { *b = 1; }
template <typename F> __global__ void kla(int *b, F f) { *b = f(1); }
void go(int *p, float *q) {
  kfn<float, deq<float>><<<1, 1>>>(p, q); krq<float><<<1, 1>>>(q); kau<3L><<<1, 1>>>(p); ktt<Bx><<<1, 1>>>(p); kpk<int, 1, 2><<<1, 1>>>(p); kco<float><<<1, 1>>>(q);
  kla<<<1, 1>>>(p, [] __device__ (int x) { return x + 1; });
}
