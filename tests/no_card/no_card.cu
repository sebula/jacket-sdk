// without a card every call answers with an error, and the error has a text a program can print
#include <cuda_runtime.h>
#include <cuda.h>
#include <stdio.h>
#include <string.h>
__global__ void set(int *p) { *p = 1; }
int main() {
    int n = 7; cudaError_t e = cudaGetDeviceCount(&n);
    const char *s = cudaGetErrorString(e), *m = cudaGetErrorName(e), *d = nullptr;
    CUresult r = cuGetErrorString(CUDA_SUCCESS, &d);
    printf("%d: %s / %s, driver's: %d\n", (int)e, s, m, (int)r);
    return e != cudaSuccess && s && strlen(s) > 5 && m && strlen(m) > 5 && r != CUDA_SUCCESS ? 0 : 1;
}
