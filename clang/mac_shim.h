/* mac_shim.h: forced into host compiles. macOS has no sem_timedwait (CCCL's pthread code names it); this polls. */
#pragma once
#if defined(__APPLE__) && !defined(__CUDA_ARCH__)
#include <semaphore.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
static inline int sem_timedwait(sem_t *s, const struct timespec *abs) {
    for (;;) {
        if (sem_trywait(s) == 0) return 0;
        struct timespec now; clock_gettime(CLOCK_REALTIME, &now);
        if (now.tv_sec > abs->tv_sec || (now.tv_sec == abs->tv_sec && now.tv_nsec >= abs->tv_nsec)) { errno = ETIMEDOUT; return -1; }
        usleep(100);
    }
}
#endif
/* assert() in device code: macOS's assert calls __assert_rtn, which has no device version (clang's wrappers give
   Linux's __assert_fail one). The device side traps, as a failed device assert does. */
#if defined(__APPLE__) && defined(__CUDA__)
#include <assert.h>
__attribute__((device)) static inline void __assert_rtn(const char *, const char *, int, const char *) { __builtin_trap(); }
#endif
#include "atomics.h"
