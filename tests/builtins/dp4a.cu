// dp4a.cu: __dp4a, its four documented forms, against the same sums made on the Mac (clang/dev_shim.h)
#include <cstdio>
#include <cstring>
#include <cuda_runtime.h>
__global__ void k(int *o, int a, int b) {
  char4 sa, sb; uchar4 ua, ub; memcpy(&sa, &a, 4); memcpy(&sb, &b, 4); memcpy(&ua, &a, 4); memcpy(&ub, &b, 4);
  o[0] = __dp4a(a, b, 100); o[1] = (int)__dp4a((unsigned)a, (unsigned)b, 100u); o[2] = __dp4a(sa, sb, 100); o[3] = (int)__dp4a(ua, ub, 100u);
}
int main() {
  int *d, h[4], bad = 0; cudaMalloc(&d, 16); unsigned x = 12345;
  for (int n = 0; n < 200; n++) {
    int a = x = x * 1664525 + 1013904223, b = x = x * 1664525 + 1013904223; k<<<1, 1>>>(d, a, b); cudaMemcpy(h, d, 16, cudaMemcpyDeviceToHost);
    int s = 100, u = 100; for (int i = 0; i < 32; i += 8) { s += (signed char)(a >> i) * (signed char)(b >> i); u += (a >> i & 255) * (b >> i & 255); }
    bad += h[0] != s || h[1] != u || h[2] != s || h[3] != u;
  }
  printf("dp4a: %s, %d of 200 wrong\n", cudaGetErrorString(cudaGetLastError()), bad); return bad;
}
