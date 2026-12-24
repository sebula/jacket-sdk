// pinned.cu: page-locked memory past the card's window (forward/fwd.c, pin_after): both APIs, more than 2 GB each; the data must arrive
#include <cstdio>
#include <cstdlib>
#include <cuda.h>
#include <cuda_runtime.h>
enum : size_t { MB = 1 << 20, BIG = 3072 * MB };
static int bad; static void is(const char *n, bool ok) { if (!ok) bad++; printf("%-34s %s\n", n, ok ? "ok" : "WRONG"); }
static bool copies(char *h, char *d) {   // the last MB of h, to the card and back
  char *e = h + BIG - MB, *b = (char *)malloc(MB); for (size_t i = 0; i < MB; i++) e[i] = (char)(i * 7 + i / 251);
  bool ok = !cudaMemcpy(d, e, MB, cudaMemcpyHostToDevice) && !cudaMemcpy(b, d, MB, cudaMemcpyDeviceToHost);
  for (size_t i = 0; i < MB; i++) ok &= b[i] == e[i]; free(b); return ok;
}
int main() {
  char *d, *p = 0, *q = 0, *r = 0, *u = (char *)malloc(BIG); unsigned f = 9;
  is("card", !cudaMalloc(&d, MB));
  is("cuMemAllocHost, 3 GB", !cuMemAllocHost((void **)&p, BIG) && copies(p, d));
  is("cuMemHostAlloc, 3 GB", !cuMemHostAlloc((void **)&q, BIG, 0) && copies(q, d));
  is("cudaHostAlloc, 3 GB", !cudaHostAlloc((void **)&r, BIG, cudaHostAllocDefault) && copies(r, d));
  is("cudaHostGetFlags", !cudaHostGetFlags(&f, r) && f != 9);
  is("cuMemHostRegister, 3 GB", !cuMemHostRegister(u, BIG, 0) && copies(u, d));
  is("cuMemHostUnregister", !cuMemHostUnregister(u));
  is("free", !cuMemFreeHost(p) && !cuMemFreeHost(q) && !cudaFreeHost(r));
  is("no error left", cudaGetLastError() == cudaSuccess);
  printf("pinned: %d wrong\n", bad); return bad;
}
