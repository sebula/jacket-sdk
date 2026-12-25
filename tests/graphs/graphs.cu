// graphs.cu: task graphs whose branches meet inside the graph, and memory pools that give memory back while streams come and go
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>
#include <cuda_runtime.h>
static int bad; static void is(const char *n, bool ok) { if (!ok) bad++; printf("%-46s %s\n", n, ok ? "ok" : "WRONG"); }
__global__ void mark(int *p, int i) { p[i] = i + 1; }
__global__ void fill(int *p, int n, int v) { for (int i = blockIdx.x * blockDim.x + threadIdx.x; i < n; i += gridDim.x * blockDim.x) p[i] = v; }

// one word per node: "-" starts at the root, digits name the nodes it waits for
static bool graph(const char *shape) {
  cudaStream_t s; int *p, o[16] = {0}, k = 0; cudaGraph_t g; cudaGraphNode_t n[16]; cudaGraphExec_t x;
  if (cudaStreamCreate(&s) || cudaMalloc(&p, sizeof o) || cudaGraphCreate(&g, 0)) return false;
  std::string t(shape); char *w = strtok(&t[0], " ");
  for (; w; w = strtok(0, " "), k++) {
    cudaGraphNode_t d[16]; int nd = 0; for (char *q = w; *q; q++) if (*q != '-') d[nd++] = n[*q - '0'];
    cudaKernelNodeParams q = {}; q.func = (void *)mark; q.gridDim = q.blockDim = dim3(1); void *a[] = {&p, &k}; q.kernelParams = a;
    if (cudaGraphAddKernelNode(&n[k], g, nd ? d : 0, nd, &q)) return false;
  }
  if (cudaGraphInstantiate(&x, g, 0)) return false;
  for (int r = 0; r < 50; r++) {
    if (cudaMemsetAsync(p, 0, sizeof o, s) || cudaGraphLaunch(x, s)) return false;
    int ms = 0; while (cudaStreamQuery(s) == cudaErrorNotReady) { usleep(1000); if (++ms > 10000) { printf("graph \"%s\" HANGS\n", shape); _exit(1); } }
    if (cudaMemcpy(o, p, sizeof o, cudaMemcpyDeviceToHost)) return false;
    for (int i = 0; i < k; i++) if (o[i] != i + 1) return false;
  }
  return !cudaGraphExecDestroy(x) && !cudaGraphDestroy(g) && !cudaFree(p) && !cudaStreamDestroy(s);
}

static bool pool(cudaMemPool_t m, int rounds) {   // sizes from 64 B to 48 MB, on a new stream each round
  static const size_t size[] = {64, 4096, 1 << 20, 3 << 20, 48 << 20, 64, 9 << 20, 256};
  for (int r = 0; r < rounds; r++) {
    cudaStream_t s; int *p[8], v; if (cudaStreamCreate(&s)) return false;
    for (int i = 0; i < 8; i++) { if (cudaMallocFromPoolAsync((void **)&p[i], size[(i + r) % 8], m, s)) return false; fill<<<64, 64, 0, s>>>(p[i], size[(i + r) % 8] / 4, r * 8 + i); }
    for (int i = 0; i < 8; i++) if (cudaMemcpyAsync(&v, p[i] + size[(i + r) % 8] / 4 - 1, 4, cudaMemcpyDeviceToHost, s) || cudaStreamSynchronize(s) || v != r * 8 + i) return false;
    for (int i = 0; i < 8; i++) if (cudaFreeAsync(p[(i * 3) % 8], s)) return false;
    if (cudaStreamSynchronize(s) || (r % 3 == 1 && cudaMemPoolTrimTo(m, r % 2 ? 0 : 8 << 20)) || cudaStreamDestroy(s)) return false;
  }
  return true;
}

int main(int c, char **) {   // any argument: the pools only
  setvbuf(stdout, 0, _IONBF, 0);
  if (c < 2) for (const char *g : {"-", "- 0 1", "- - 01", "- - 0 1 23", "- - - 012", "- - 01 2", "- 0 0 12"}) is((std::string("graph ") + g).c_str(), graph(g));
  cudaMemPool_t m; is("default memory pool", !cudaDeviceGetDefaultMemPool(&m, 0));
  is("memory pool, given back at once", pool(m, 12));
  unsigned long long keep = ~0ull; is("memory pool, kept", !cudaMemPoolSetAttribute(m, cudaMemPoolAttrReleaseThreshold, &keep) && pool(m, 12));
  bool a = false, b = false; std::thread t([&] { a = pool(m, 12); }), u([&] { b = pool(m, 12); }); t.join(); u.join(); is("memory pool, two threads", a && b);
  is("no error left", cudaGetLastError() == cudaSuccess);
  printf("graphs: %d wrong\n", bad); return bad;
}
