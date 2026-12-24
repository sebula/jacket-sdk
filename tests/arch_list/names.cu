/* names: the kernel name check must take static, unnamed-namespace and template kernels, variables and a string that
   only looks like a kernel. With -DBAD or -DBAD2 a name holds the generations, right only when every pass has the whole list. */
#include <cuda_runtime.h>
template <int...> struct L {};
namespace ns { __device__ int counter; __global__ void bump(int n) { counter += n; } }
template <typename T> static __global__ void st(int *p) { *p = sizeof(T); }
namespace { template <typename T> __global__ void an(int *p) { *p = sizeof(T); } }
const char *fake = "_ZN2ns7missingEi"; void *kk = (void *)ns::bump;
void go(int *p) {
#ifdef BAD
  st<L<__CUDA_ARCH_LIST__>><<<1, 1>>>(p);
#elif defined BAD2
  an<L<__CUDA_ARCH_LIST__>><<<1, 1>>>(p);
#else
  st<int><<<1, 1>>>(p); an<int><<<1, 1>>>(p);
#endif
}
