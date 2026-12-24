// runtime_add.cu: a kernel launched with <<<>>>, through the CUDA Runtime API.
#include <stdio.h>
#include <stdlib.h>
#include <cuda_runtime.h>

__global__ void add(const float *a, const float *b, float *c, int n) {
  int i = blockIdx.x * blockDim.x + threadIdx.x;
  if (i < n) c[i] = a[i] + b[i];
}

#define CHECK(x) do { cudaError_t e_ = (x); if (e_) { printf("%s: %s (%s)\n", #x, cudaGetErrorString(e_), cudaGetErrorName(e_)); return 1; } } while (0)

int main(void) {
  int n = 1 << 20, count = 0;
  CHECK(cudaGetDeviceCount(&count));
  printf("%d card(s)\n", count);
  float *a = (float *)malloc(n * 4), *b = (float *)malloc(n * 4), *c = (float *)malloc(n * 4);
  for (int i = 0; i < n; i++) { a[i] = i; b[i] = 2 * i; }
  float *da, *db, *dc;
  CHECK(cudaMalloc((void **)&da, n * 4)); CHECK(cudaMalloc((void **)&db, n * 4)); CHECK(cudaMalloc((void **)&dc, n * 4));
  CHECK(cudaMemcpy(da, a, n * 4, cudaMemcpyHostToDevice));
  CHECK(cudaMemcpy(db, b, n * 4, cudaMemcpyDefault));
  CHECK(cudaMemset(dc, 0, n * 4));
  add<<<(n + 255) / 256, 256>>>(da, db, dc, n);
  CHECK(cudaGetLastError());
  CHECK(cudaDeviceSynchronize());
  CHECK(cudaMemcpy(c, dc, n * 4, cudaMemcpyDeviceToHost));
  int wrong = 0;
  for (int i = 0; i < n; i++) if (c[i] != 3.0f * i) wrong++;
  printf("add: %d of %d wrong\n", wrong, n);
  CHECK(cudaFree(da)); CHECK(cudaFree(db)); CHECK(cudaFree(dc));
  return wrong != 0;
}
