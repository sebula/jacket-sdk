// call_cost.c: what one Driver API call costs through Jacket (cuCtxGetDevice: no card work), and a launch-free
// sync, measured over many calls.
#include <stdio.h>
#include <time.h>
#include <cuda.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(void) {
  CUdevice d; CUcontext c;
  if (cuInit(0) || cuDeviceGet(&d, 0) || cuDevicePrimaryCtxRetain(&c, d) || cuCtxSetCurrent(c)) { printf("start failed\n"); return 1; }
  int n = 100000; double t = now();
  for (int i = 0; i < n; i++) cuCtxGetDevice(&d);
  double a = (now() - t) / n * 1e6;
  t = now(); for (int i = 0; i < n / 10; i++) cuCtxSynchronize();
  double b = (now() - t) / (n / 10) * 1e6;
  printf("cuCtxGetDevice: %.2f us per call, cuCtxSynchronize: %.2f us per call\n", a, b);
  return 0;
}
