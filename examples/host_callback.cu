// host_callback.cu: functions of this program that the card's runtime calls back (cudaLaunchHostFunc,
// cudaStreamAddCallback). NVIDIA's runtime runs them on a thread of its own once the work before them is done; here
// they run as this program's own code (the pass-through brings the call back, split.h).
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <cuda_runtime.h>

__global__ void fill(int *p, int n, int v) {
  int i = blockIdx.x * blockDim.x + threadIdx.x;
  if (i < n) p[i] = v;
}

#define CHECK(x) do { cudaError_t e_ = (x); if (e_) { printf("%s: %s (%s)\n", #x, cudaGetErrorString(e_), cudaGetErrorName(e_)); return 1; } } while (0)

struct seen { int *host; int n, want, ok, calls; pthread_t thread; };
static void host_fn(void *u) {   // runs after the copy: the data must be there
  struct seen *s = (struct seen *)u;
  int good = 1;
  for (int i = 0; i < s->n; i++) if (s->host[i] != s->want) { good = 0; break; }
  s->ok += good; s->calls++; s->thread = pthread_self();
}
static void stream_cb(cudaStream_t st, cudaError_t status, void *u) { (void)st; if (!status) host_fn(u); }

int main(void) {
  int n = 1 << 20; int *d, *h = (int *)malloc(n * 4);
  cudaStream_t st; CHECK(cudaStreamCreate(&st)); CHECK(cudaMalloc((void **)&d, n * 4));
  struct seen s = { h, n, 0, 0, 0, 0 };
  for (int k = 1; k <= 100; k++) {
    s.want = k;
    fill<<<(n + 255) / 256, 256, 0, st>>>(d, n, k);
    CHECK(cudaMemcpyAsync(h, d, n * 4, cudaMemcpyDeviceToHost, st));
    if (k % 2) CHECK(cudaLaunchHostFunc(st, host_fn, &s)); else CHECK(cudaStreamAddCallback(st, stream_cb, &s, 0));
    CHECK(cudaStreamSynchronize(st));
  }
  printf("host functions: %d of 100 called, %d saw the data, on %s thread\n", s.calls, s.ok,
         pthread_equal(s.thread, pthread_self()) ? "this" : "another");
  return s.calls == 100 && s.ok == 100 ? 0 : 1;
}
