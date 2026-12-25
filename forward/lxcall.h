/* lxcall.h: a call from Mac code into Linux code running in lxrun, shared by lxrun, the Mac
 * program's side and the Linux helper that serves calls (each product has its own). Both sides are arm64 with the same calling
 * convention, and pointers are the same on both (split.h), so a call is its registers: x0-x8, q0-q7 and the first words of the
 * stack. The result comes back in the same places (x0, x1, q0-q3). Offsets are used by the assembly: keep them. */
#ifndef LXRUN_LXCALL_H
#define LXRUN_LXCALL_H
#include <stdint.h>

#define LXCALL_STACK 16                 /* stack words passed (arguments past the registers) */
struct lxcall {
    uint64_t fn;                        /*   0: the Linux function */
    uint64_t x[9];                      /*   8: x0-x8 */
    uint64_t q[16];                     /*  80: q0-q7, low then high */
    uint64_t nstack;                    /* 208: stack words to pass (even) */
    uint64_t stack[LXCALL_STACK];       /* 216 */
};
/* a call the other way: Linux code calling a function of the Mac program (a callback). lxrun fills c with the
   Linux thread's registers and bumps req; the program makes the call and sets done = req, the result in c. */
struct lxcb {
    volatile uint32_t req, done, pad[2];
    struct lxcall c;
};
/* one per Mac thread that calls in, served by one Linux thread */
struct lxslot {
    volatile uint32_t req, resp;        /* the caller bumps req; the server sets resp = req when the call is done */
    volatile uint32_t started, bell;    /* bell: bumped (and woken) when resp or cb.req changes; the caller waits on it */
    struct lxcall c;
    struct lxcb cb;                     /* a callback made while this slot's call runs: the caller's thread makes it */
    /* The fast way (lxready.user[LXREADY_FAST] = 1, and only then): a call without entering or leaving the VM, both sides
       looking at req and resp for a while. A side that stops looking says so before it sleeps, looks once more, and is woken
       only then. */
    volatile uint32_t fast;             /* set by the caller: it keeps to this */
    volatile uint32_t caller_sleeps, server_sleeps;
    volatile uint32_t gen;              /* lxrun's count of memory changes this slot's thread has surely seen; another one now
                                           (*(uint32_t *)user[LXREADY_GEN]): it goes through LXSYS_SERVE before the call */
};
/* what the helper hands lxrun when it is ready; lxrun copies it whole to the program (struct lxboot, split.h), so
   its size is fixed: a helper's own entry points go in user[] (user[0], user[LXREADY_ENDS]: lxrun's) */
#define LXREADY_USER 12
struct lxready {
    uint64_t dlopen, dlsym, dlerror;    /* the helper's libc functions, called like any other */
    uint64_t new_worker;                /* struct lxslot *new_worker(void): a new slot, with a Linux thread serving it */
    uint64_t user[LXREADY_USER];        /* the helper's own (zero if unused) */
};
#define LXSYS_READY 0x4c5800            /* x0: struct lxready *; returns the first slot (served by the main thread) */
#define LXSYS_SERVE 0x4c5801            /* x0: struct lxslot *; finishes the last call, returns the next one's lxcall. x1 = 1: resp is
                                           set already, the caller may sleep and is woken */
/* split mode: calls lxrun answers itself, by these numbers in fn (no function has such an address) */
#define LXFN_GONE 0x4c5802              /* x0-x7: up to four ranges lo, hi (0, 0: none) where the program unmapped memory or mapped
                                           new: what lxrun has of them is dropped. x8: 1 if they reach over other memory too */
#define LXFN_NOPIN 0x4c5803             /* from now on no memory of the program's own is moved into the device's window (a
                                           driver's library then copies through its own buffers) */
#define LXFN_END 0x4c5804               /* the program's thread this slot was for has ended: the Linux thread serving it gets this as
                                           its next call (not waited for), and ends. Only to a helper that says user[LXREADY_ENDS] = 1 */
#define LXREADY_ENDS 1
#define LXREADY_FAST 2                  /* lxrun sets it to 1 for the program: the helper and lxrun both know the fast way */
#define LXREADY_GEN 3                   /* the helper's: a word (uint32_t *) where lxrun keeps its count; stays 0 with an older lxrun */
#endif
