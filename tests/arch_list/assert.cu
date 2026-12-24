/* assert() in device code without NDEBUG: one that holds changes nothing, one that fails stops the kernel */
#include <assert.h>
#include <stdio.h>
#include <cuda_runtime.h>
__global__ void k(int *p, int v) { assert(v > 0); *p = v; }
int main() {
    int *p, h = 0; cudaMalloc((void **)&p, 4);
    k<<<1, 1>>>(p, 7); cudaMemcpy(&h, p, 4, cudaMemcpyDeviceToHost);
    printf("holds: %d %s\n", h, cudaGetErrorString(cudaGetLastError()));
    k<<<1, 1>>>(p, -1); printf("fails: %s\n", cudaDeviceSynchronize() ? "stopped" : "went on");
}
