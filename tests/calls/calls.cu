// calls.cu SECONDS: many threads calling at once, with pauses around the time a side stops looking and sleeps, callbacks,
// and memory unmapped and mapped again at the same address: every result is checked.
#include <cuda_runtime.h>
#include <sys/mman.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
__global__ void plus1(int* p, int n) { int i = blockIdx.x * blockDim.x + threadIdx.x; if (i < n) p[i] += 1; }
static std::atomic<long> bad{0}, calls{0}, cbs{0}, launches{0};
static void cb(void* v) { (*(std::atomic<int>*)v)++; cbs++; }
static void* fresh(size_t len) { return mmap(0, len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0); }
int main(int c, char** v) {
  auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(c > 1 ? atof(v[1]) : 10);
  std::vector<std::thread> T;
  for (int t = 0; t < 8; t++) T.emplace_back([=] {
    unsigned r = 77 * t + 1; int n = 40000, sent = 0; int* d; std::atomic<int> got{0}; cudaStream_t s;
    if (cudaMalloc(&d, n * 4) || cudaStreamCreate(&s)) { bad++; return; }
    for (long k = 0; std::chrono::steady_clock::now() < end; k++) {
      size_t len = (rand_r(&r) % 60) * 16384 + 262144;
      int *h = (int*)fresh(len), *b = (int*)fresh(len), base = rand_r(&r) / 2, m = 1 + rand_r(&r) % 6;
      for (int i = 0; i < n; i++) h[i] = base + i;
      if (cudaMemcpyAsync(d, h, n * 4, cudaMemcpyHostToDevice, s)) bad++;
      for (int i = 0; i < m; i++) { plus1<<<(n + 255) / 256, 256, 0, s>>>(d, n); launches++; }
      if (rand_r(&r) % 4 == 0) { if (cudaLaunchHostFunc(s, cb, &got)) bad++; sent++; }
      for (int i = rand_r(&r) % 50; i > 0; i--) { cudaStreamQuery(s); calls++; }
      if (rand_r(&r) % 8 == 0) usleep(rand_r(&r) % 60);
      if (cudaMemcpyAsync(b, d, n * 4, cudaMemcpyDeviceToHost, s) || cudaStreamSynchronize(s)) bad++;
      for (int i = 0; i < n; i++) if (b[i] != base + i + m) {
        if (bad++ < 5) printf("thread %d round %ld: %d at %d, not %d\n", t, k, b[i], i, base + i + m);
        break;
      }
      munmap(h, len); munmap(b, len);
    }
    cudaStreamSynchronize(s);
    if (got != sent) { bad++; printf("callbacks %d of %d\n", (int)got, sent); }
    cudaStreamDestroy(s); cudaFree(d);
  });
  for (auto& t : T) t.join();
  printf("%ld launches, %ld small calls, %ld callbacks: %ld wrong\n", (long)launches, (long)calls, (long)cbs, (long)bad);
  return bad != 0;
}
