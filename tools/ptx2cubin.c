/* ptx2cubin.c: PTX to the card's machine code (a cubin), ahead of time, with NVIDIA's nvJitLink (its public API:
 * docs.nvidia.com/cuda/nvjitlink). A Linux arm64 program: built against the toolkit's nvJitLink.h on your Mac and
 * run by Jacket's lxrun, with NVIDIA's libnvJitLink.so beside it. Replaces ptxas, which lxrun can't load.
 *   ptx2cubin -arch=sm_120 [-O3 ...] IN.ptx OUT.cubin     (options go to nvJitLink as they are) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <nvJitLink.h>

static char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); rewind(f);
    char *b = malloc(l + 1); *n = fread(b, 1, l, f); b[*n] = 0; fclose(f);
    return b;
}
int main(int argc, char **argv) {
    const char *opts[64]; int no = 0; const char *in = NULL, *out = NULL;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && no < 64) opts[no++] = argv[i];
        else if (!in) in = argv[i]; else out = argv[i];
    }
    if (!in || !out) { fprintf(stderr, "usage: ptx2cubin -arch=sm_NN [options] IN.ptx OUT.cubin\n"); return 2; }
    size_t n; char *ptx = slurp(in, &n);
    if (!ptx) { perror(in); return 1; }
    nvJitLinkHandle h;
    if (nvJitLinkCreate(&h, no, opts) != NVJITLINK_SUCCESS) { fprintf(stderr, "ptx2cubin: nvJitLinkCreate failed\n"); return 1; }
    int bad = nvJitLinkAddData(h, NVJITLINK_INPUT_PTX, ptx, n + 1, in) != NVJITLINK_SUCCESS || nvJitLinkComplete(h) != NVJITLINK_SUCCESS;
    if (bad) {
        size_t ls = 0; nvJitLinkGetErrorLogSize(h, &ls);
        char *log = calloc(1, ls + 1); if (ls) nvJitLinkGetErrorLog(h, log);
        fprintf(stderr, "ptx2cubin: %s: %s\n", in, ls ? log : "failed");
        return 1;
    }
    size_t cs = 0; nvJitLinkGetLinkedCubinSize(h, &cs);
    char *cubin = malloc(cs); nvJitLinkGetLinkedCubin(h, cubin);
    FILE *f = fopen(out, "wb"); if (!f || fwrite(cubin, 1, cs, f) != cs) { perror(out); return 1; }
    fclose(f); nvJitLinkDestroy(&h);
    return 0;
}
