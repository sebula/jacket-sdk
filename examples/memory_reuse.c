/* memory_reuse: a test of Jacket itself. Program memory that is unmapped and mapped again at the same address, or read-only
   first and changed later (mprotect), copied to the card and back.
   Every copy must see the memory as it is now. And file names in the program's memory (cuModuleLoad). Sizes on both sides of what the driver copies through its own buffers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <pthread.h>
#include <cuda.h>
#define CK(x) do { CUresult r_ = (x); if (r_) { printf("%s: error %d\n", #x, r_); return 1; } } while (0)
static size_t wrong(const unsigned *p, size_t n, unsigned seed) { size_t w = 0; for (size_t i = 0; i < n; i++) w += p[i] != seed + (unsigned)i; return w; }
static void *fresh(void *at, size_t len) { return mmap(at, len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE | (at ? MAP_FIXED : 0), -1, 0); }
static CUcontext ctx;
/* p's contents to the card and back into memory that is always the same: words wrong */
static int check(CUdeviceptr g, unsigned *p, unsigned *back, size_t len, unsigned seed, size_t *w) {
  for (size_t i = 0; i < len / 4; i++) p[i] = seed + (unsigned)i;
  CK(cuMemcpyHtoD(g, p, len)); memset(back, 0, len); CK(cuMemcpyDtoH(back, g, len)); *w += wrong(back, len / 4, seed); return 0;
}
static void *thread(void *u) {   /* malloc and free of many sizes at once in several threads */
  unsigned id = (unsigned)(size_t)u, x = id * 7919 + 1; size_t *w = calloc(1, sizeof *w); CUdeviceptr g; unsigned *back = malloc(24 << 20);
  cuCtxSetCurrent(ctx); if (cuMemAlloc(&g, 24 << 20)) { *w = 1; return w; }
  for (int r = 0; r < 150; r++) { x = x * 1103515245 + 12345; size_t len = ((size_t)(x >> 8) % (r % 3 ? 300000 : 6000000) + 1) * 4;
    unsigned *p = malloc(len); if (check(g, p, back, len, x, w)) *w += 1; free(p); }
  cuMemFree(g); return w;
}
/* read-only when the card first gets it, then writable and changed, read-only again, written by a copy from the card.
   kind 0: plain memory, 1: never written before, 2: shared with a child, 3: a private file mapping. Words wrong in w */
static int protect(CUdeviceptr g, int kind, size_t len, size_t *w) {
  size_t n = len / 4; unsigned *back = malloc(len), *p; pid_t k = 0;
  if (kind == 3) {
    char name[] = "/tmp/reuse.XXXXXX"; int f = mkstemp(name); unlink(name); for (size_t i = 0; i < n; i++) back[i] = 1 + (unsigned)i;
    if (write(f, back, len) != (ssize_t)len) return 1; p = mmap(NULL, len, PROT_READ, MAP_PRIVATE, f, 0); close(f);
  } else { p = fresh(NULL, len); if (kind != 1) for (size_t i = 0; i < n; i++) p[i] = 1 + (unsigned)i; mprotect(p, len, PROT_READ); }
  if (kind == 2 && !(k = fork())) { usleep(100000); _exit(0); }
  CK(cuMemcpyHtoD(g, p, len)); memset(back, 7, len); CK(cuMemcpyDtoH(back, g, len));
  if (kind == 1) for (size_t i = 0; i < n; i++) *w += back[i] != 0; else *w += wrong(back, n, 1);
  for (unsigned r = 1; r <= 2; r++) {
    mprotect(p, len, PROT_READ | PROT_WRITE); for (size_t i = 0; i < n; i++) p[i] = r * 5000 + (unsigned)i; if (r == 2) mprotect(p, len, PROT_READ);
    CK(cuMemcpyHtoD(g, p, len)); memset(back, 7, len); CK(cuMemcpyDtoH(back, g, len)); *w += wrong(back, n, r * 5000); }
  mprotect(p, len, PROT_READ | PROT_WRITE); memset(p, 0, len); CK(cuMemcpyDtoH(p, g, len)); *w += wrong(p, n, 10000);
  if (k) waitpid(k, NULL, 0); munmap(p, len); free(back); return 0;
}
static int more(CUdeviceptr g) {
  size_t len = 20 << 20, w[4] = { 0 }; unsigned *back = malloc(len); int bad = 0;
  unsigned *p = fresh(NULL, len);   /* a fork leaves the memory copy-on-write */
  for (unsigned r = 0; r < 4; r++) { if (check(g, p, back, len, r * 77 + 5, &w[0])) return 1; pid_t k = fork(); if (!k) { p[1] = 0; usleep(20000); _exit(0); } if (check(g, p, back, len, r * 91 + 6, &w[0])) return 1; waitpid(k, NULL, 0); }
  char name[] = "/tmp/reuse.XXXXXX"; int f = mkstemp(name); unlink(name); ftruncate(f, len);   /* a private file mapping */
  unsigned *m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE, f, 0); CK(cuMemcpyHtoD(g, m, len));
  for (unsigned r = 0; r < 3; r++) if (check(g, m, back, len, r * 13 + 1, &w[1])) return 1;
  for (unsigned r = 0; r < 6; r++) {   /* registered by the program, unregistered, unmapped, used again */
    if (r) fresh(p, len);
    p[7] = 1; CUresult e = cuMemHostRegister(p, len, 0); if (e) { printf("register: error %d\n", e); return 1; }
    for (unsigned q = 0; q < 3; q++) if (check(g, p, back, len, r * 1001 + q, &w[2])) return 1;
    CK(cuMemHostUnregister(p)); if (check(g, p, back, len, r + 5000, &w[2])) return 1; munmap(p, len); }
  pthread_t t[4]; for (size_t i = 0; i < 4; i++) pthread_create(&t[i], NULL, thread, (void *)(i + 1));
  for (int i = 0; i < 4; i++) { size_t *r; pthread_join(t[i], (void **)&r); w[3] += *r; }
  const char *n[] = { "after fork", "private file", "registered", "4 threads, malloc" };
  for (int i = 0; i < 4; i++) { printf("%s: %zu words wrong\n", n[i], w[i]); bad |= w[i] != 0; } return bad;
}
/* a module loaded from a file: the driver opens the name where the program has it, memory it has not seen before.
   Names in malloc's memory and across the end of a page. Loads that went wrong */
static int modules(void) {
  static const char ptx[] = ".version 8.0\n.target sm_80\n.address_size 64\n.visible .entry k() { ret; }\n";
  char name[] = "/tmp/reuse.XXXXXX"; int f = mkstemp(name), bad = 0; if (f < 0 || write(f, ptx, sizeof ptx - 1) != sizeof ptx - 1) return 1;
  close(f); size_t n = strlen(name) + 1;
  for (int i = 0; i < 64; i++) {
    char *b = i % 2 ? malloc(i * 40 + n) : fresh(NULL, 32768), *p = i % 2 ? b + i * 40 : b + 16384 - (i / 2) % n; CUmodule m;
    memcpy(p, name, n); if (cuModuleLoad(&m, p)) bad++; else cuModuleUnload(m);
    p[n - 2] ^= 1; if (cuModuleLoad(&m, p) != 301) bad++;   /* no such file: CUDA_ERROR_FILE_NOT_FOUND */
  }   /* the names are kept, so each is at an address of its own */
  unlink(name); return bad;
}
int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  CUdevice d; CUcontext c; CUdeviceptr g; int bad = 0;
  CK(cuInit(0)); CK(cuDeviceGet(&d, 0)); CK(cuDevicePrimaryCtxRetain(&c, d)); CK(cuCtxSetCurrent(c)); ctx = c;
  size_t sizes[] = { 16384, 256 << 10, 4 << 20, 33 << 20, 150 << 20 };
  CK(cuMemAlloc(&g, 150 << 20));
  for (int s = 0; s < 5; s++) { size_t len = sizes[s], n = len / 4, up = 0, down = 0;
    unsigned *back = malloc(len), *a = fresh(NULL, len), *b = fresh(NULL, len);
    for (unsigned r = 1; r <= 4; r++) {
      if (r > 1) { munmap(a, len); munmap(b, len); fresh(a, len); fresh(b, len); }
      for (size_t i = 0; i < n; i++) a[i] = r * 1000003u + (unsigned)i;
      CK(cuMemcpyHtoD(g, a, len));
      CK(cuMemcpyDtoH(back, g, len)); up += wrong(back, n, r * 1000003u);
      CK(cuMemcpyDtoH(b, g, len)); down += memcmp(b, back, len) != 0;
    }
    printf("%6zu KB: %zu of %zu words wrong on the card, %zu of 4 copies back wrong\n", len >> 10, up, n * 4, down);
    bad |= up || down; free(back); munmap(a, len); munmap(b, len); }
  bad |= more(g);
  const char *kinds[] = { "plain", "never written", "after fork", "private file" };
  for (int k = 0; k < 4; k++) { size_t w = 0;
    for (int s = 0; s < 4; s++) if (protect(g, k, (size_t[]){ 4096, 65536, 1 << 20, 8 << 20 }[s], &w)) return 1;
    printf("read-only first, %s: %zu words wrong\n", kinds[k], w); bad |= w != 0; }
  { int w = modules(); printf("module files: %d of 128 loads wrong\n", w); bad |= w != 0; }
  puts(bad ? "WRONG" : "ALL OK"); return bad;
}
