#include <cuda_runtime.h>
#include <stdio.h>
#include "k.h"
__global__ void only_a(int *p) { *p = 1; }
void *keep_a = (void *)only_a;
int main() { run<1>("a"); b(); c(); }
