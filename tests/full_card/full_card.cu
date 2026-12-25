// full_card.cu: a program that fills the card and ends must leave the card usable, also for programs that started while it was full
//   it starts itself as: fill (takes all memory, waits for the end of its input), use (a small kernel)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <cuda_runtime.h>
__global__ void one(int *p) { *p = 1; }

static int fill(int spare) {   // spare: MB left free
  void *p, *keep = 0; if (spare) cudaMalloc(&keep, (size_t)spare << 20);
  for (size_t n = (size_t)1 << 30; n >= 1 << 20; ) if (cudaMalloc(&p, n)) n /= 2;
  if (keep) cudaFree(keep);
  printf("full\n"); fflush(stdout); getchar(); _exit(0);   // ends as a killed program does: nothing given back
}
// a program that starts while the card is full, is refused, and stays: others must be able to start
static int stay() { void *p; int e = cudaMalloc(&p, 1 << 20); printf("%s\n", cudaGetErrorName((cudaError_t)e)); fflush(stdout); getchar(); _exit(0); }
static int use() {
  int *p, v = 0; cudaStream_t s;
  return cudaStreamCreate(&s) || cudaMalloc(&p, 64 << 20) || cudaMemsetAsync(p, 0, 4, s) ? 1
       : (one<<<1, 1, 0, s>>>(p), cudaStreamSynchronize(s) || cudaMemcpy(&v, p, 4, cudaMemcpyDeviceToHost) || v != 1);
}
static pid_t start(const char *me, const char *how, int in, int out) {
  pid_t p = fork(); if (p) return p;
  if (in >= 0) dup2(in, 0); if (out >= 0) dup2(out, 1);
  for (int f = 3; f < 64; f++) close(f);
  execl(me, me, how, (char *)0); _exit(127);
}
static int run(const char *me, const char *how) { int st = 1; waitpid(start(me, how, -1, -1), &st, 0); return st; }

int main(int argc, char **argv) {
  if (argc > 1) return !strcmp(argv[1], "fill") ? fill(argc > 2 ? atoi(argv[2]) : 0) : !strcmp(argv[1], "stay") ? stay() : use();
  if (run(argv[0], "use")) { puts("full card: 1 wrong (the card can't be used before the test)"); return 1; }
  int bad = 0;
  for (int how = 0; how < 2; how++) {   // the filling program ends by itself, then is killed
    int in[2], out[2], st; char c; if (pipe(in) || pipe(out)) return 1;
    pid_t f = start(argv[0], "fill", in[0], out[1]); close(in[0]); close(out[1]);
    if (read(out[0], &c, 1) != 1) { puts("full card: 1 wrong (it didn't fill)"); return 1; }
    int refused = 0; for (int i = 0; i < 2; i++) refused += run(argv[0], "use") != 0;
    if (how) kill(f, SIGKILL);
    close(in[1]); waitpid(f, &st, 0); close(out[0]);
    int ok = 0; for (int i = 0; i < 10 && !ok; i++) { usleep(300000); ok = !run(argv[0], "use"); }   // its memory comes back within a moment
    printf("filled, %s; %d of 2 refused while full; then %s\n", how ? "killed" : "ended", refused, ok ? "ok" : "WRONG"); bad += !ok;
  }
  {   // a program that was refused on the full card is still there when the card is free again
    int in[2], out[2], in2[2], out2[2], st; char c; if (pipe(in) || pipe(out) || pipe(in2) || pipe(out2)) return 1;
    pid_t f = start(argv[0], "fill", in[0], out[1]); close(in[0]); close(out[1]); int full = read(out[0], &c, 1) == 1;
    pid_t w = start(argv[0], "stay", in2[0], out2[1]); close(in2[0]); close(out2[1]);
    char said[64] = ""; int n = full ? (int)read(out2[0], said, 63) : 0; said[n > 0 ? n - 1 : 0] = 0;
    close(in[1]); waitpid(f, &st, 0); close(out[0]);
    int ok = 0; for (int i = 0; i < 10 && !ok && n > 0; i++) { usleep(300000); ok = !run(argv[0], "use") && !run(argv[0], "use"); }
    close(in2[1]); waitpid(w, &st, 0); close(out2[0]);
    printf("started on a full card (%s) and still running; other programs %s\n", said, ok ? "ok" : "WRONG"); bad += !ok;
  }
  printf("full card: %d wrong\n", bad); return bad;
}
