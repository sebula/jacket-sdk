/* driver_add: the driver API end to end on the card: a hand-written PTX kernel (c[i] = a[i] + b[i]) loaded,
   launched and checked. Built with plain clang against NVIDIA's cuda.h. */
#include <stdio.h>
#include <stdlib.h>
#include <cuda.h>

static const char ptx[] =
  ".version 7.0\n.target sm_52\n.address_size 64\n"
  ".visible .entry add(.param .u64 a, .param .u64 b, .param .u64 c, .param .u32 n)\n{\n"
  "  .reg .pred p; .reg .b32 r<5>; .reg .b64 d<10>; .reg .f32 f<4>;\n"
  "  ld.param.u64 d1, [a]; ld.param.u64 d2, [b]; ld.param.u64 d3, [c]; ld.param.u32 r1, [n];\n"
  "  mov.u32 r2, %ctaid.x; mov.u32 r3, %ntid.x; mov.u32 r4, %tid.x; mad.lo.s32 r2, r2, r3, r4;\n"
  "  setp.ge.u32 p, r2, r1; @p bra done;\n"
  "  mul.wide.u32 d4, r2, 4; add.s64 d5, d1, d4; add.s64 d6, d2, d4; add.s64 d7, d3, d4;\n"
  "  ld.global.f32 f1, [d5]; ld.global.f32 f2, [d6]; add.f32 f3, f1, f2; st.global.f32 [d7], f3;\n"
  "done:\n  ret;\n}\n";

#define CK(x) do { CUresult r_ = (x); if (r_) { const char *s = 0; cuGetErrorName(r_, &s); \
  fprintf(stderr, "%s: %d %s\n", #x, r_, s ? s : ""); return 1; } } while (0)

int main(void) {
  CK(cuInit(0));
  CUdevice dev; char name[256]; int major, minor; size_t mem;
  CK(cuDeviceGet(&dev, 0));
  CK(cuDeviceGetName(name, sizeof name, dev));
  CK(cuDeviceGetAttribute(&major, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
  CK(cuDeviceGetAttribute(&minor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
  CK(cuDeviceTotalMem(&mem, dev));
  printf("%s, compute %d.%d, %zu MB\n", name, major, minor, mem >> 20);
  CUcontext ctx; CK(cuDevicePrimaryCtxRetain(&ctx, dev)); CK(cuCtxSetCurrent(ctx));
  CUmodule mod; CUfunction fn;
  CK(cuModuleLoadData(&mod, ptx));
  CK(cuModuleGetFunction(&fn, mod, "add"));
  unsigned n = 1 << 20;
  float *a = malloc(n * 4), *b = malloc(n * 4), *c = malloc(n * 4);
  for (unsigned i = 0; i < n; i++) { a[i] = (float)i; b[i] = 2.0f * (float)i; }
  CUdeviceptr da, db, dc;
  CK(cuMemAlloc(&da, n * 4)); CK(cuMemAlloc(&db, n * 4)); CK(cuMemAlloc(&dc, n * 4));
  CK(cuMemcpyHtoD(da, a, n * 4)); CK(cuMemcpyHtoD(db, b, n * 4));
  void *args[] = {&da, &db, &dc, &n};
  CK(cuLaunchKernel(fn, (n + 255) / 256, 1, 1, 256, 1, 1, 0, 0, args, 0));
  CK(cuCtxSynchronize());
  CK(cuMemcpyDtoH(c, dc, n * 4));
  unsigned bad = 0;
  for (unsigned i = 0; i < n; i++) if (c[i] != 3.0f * (float)i) bad++;
  printf("add: %u of %u wrong\n", bad, n);
  cuMemFree(da); cuMemFree(db); cuMemFree(dc);
  return bad != 0;
}
