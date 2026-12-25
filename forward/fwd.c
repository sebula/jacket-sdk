/* fwd.c: the Mac side of the pass-through. A Mac program calls a Linux library's functions (NVIDIA's libcuda.so,
 * libcudart.so, ...) as if they were Mac ones: each name it imports is a stub (stubgen.sh, from the program's own
 * imports) that ends here with its registers. The first call starts Jacket's lxrun as a process of its own (it holds
 * the hypervisor entitlement; this program needs none and is not changed), shares memory with it (split.h), and
 * lxrun starts the Linux helper (host.c), which loads the libraries. Each Mac thread then gets a Linux thread that
 * makes its calls.
 *
 * One copy per process (libjacket-forward.dylib): each program or library that calls NVIDIA's has a table of its
 * own (table.h, linked into it), passed with every call; its libraries load the first time it's used.
 *
 * Where Jacket installs it (/Library/Application Support/Jacket/runtime, a link to the
 * user's own ~/Library/Application Support/Jacket/runtime) it has lxrun, vdso.so, the
 * Linux root (root/) and the card's firmware (firmware/) beside it, and needs no settings. Environment, to use
 * others: JACKET_ROOT (the Linux root), JACKET_LIBS (more libraries to load at start, separated by ':'),
 * JACKET_LXRUN (lxrun), JACKET_FIRMWARE (the card's firmware),
 * JACKET_TRACE (print each call and its result). */
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <servers/bootstrap.h>
#include <os/os_sync_wait_on_address.h>
#include <os/lock.h>
#include <stdatomic.h>
#include "split.h"
#include "images.h"
#include "table.h"
#include <zlib.h>

extern char **environ;

static struct lxboot *lb;
static pthread_mutex_t slot0_lk = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static pthread_mutex_t load_lk = PTHREAD_MUTEX_INITIALIZER;
static const char *first_libs;   /* the first table's libraries: loaded as lxrun starts */
static const struct jk_table *first_table;
#include <dirent.h>
/* NVIDIA's libraries that pip installed with a Python package (nvidia-cublas, nvidia-cudnn-cu13, ...) are in the
   same environment's site-packages/nvidia/<package>/lib, as on Linux. For a table in a library inside site-packages:
   those folders, ':'-separated, in out (empty if none). The Linux side reads them where they are (lxrun passes
   /Users and /private paths through to the Mac's files). */
static void nv_dirs(const void *in, char *out, size_t cap) {
    out[0] = 0; Dl_info di; if (!dladdr(in, &di) || !di.dli_fname) return;
    const char *f = di.dli_fname, *p = strstr(f, "/site-packages/"); if (!p) p = strstr(f, "/dist-packages/");
    if (!p) return;
    char base[1200]; snprintf(base, sizeof base, "%.*s/nvidia", (int)(p - f + 14), f);
    DIR *d = opendir(base); if (!d) return;
    size_t n = 0; struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char lib[1500]; snprintf(lib, sizeof lib, "%s/%s/lib", base, e->d_name);
        if (access(lib, F_OK)) continue;
        int w = snprintf(out + n, cap - n, "%s%s", n ? ":" : "", lib);
        if (w < 0 || (size_t)w >= cap - n) { out[n] = 0; break; }
        n += (size_t)w;
    }
    closedir(d);
}
/* a library's name as the Linux side should open it: its path in one of dirs if it's there, else the name (Jacket's
   own Linux root then) */
static void resolve(const char *name, const char *dirs, char *out, size_t cap) {
    char *l = strdup(dirs), *sv = NULL;   /* strtok_r: load() walks its list with one too */
    for (char *t = strtok_r(l, ":", &sv); t; t = strtok_r(NULL, ":", &sv)) {
        snprintf(out, cap, "%s/%s", t, name);
        if (!access(out, F_OK)) { free(l); return; }
    }
    free(l); snprintf(out, cap, "%s", name);
}
/* this thread's slot; one per depth: a callback (lxcb) that calls into Linux again can't use the slot whose call is
   waiting for it. Kept under a pthread key, not in a thread variable: when the thread ends, its Linux threads end too
   (slots_end), after the thread's other destructors, which may still call NVIDIA's code. */
#define JK_DEPTH 8
struct slots { struct lxslot *s[JK_DEPTH]; int rounds; };
static pthread_key_t slots_key; static __thread int depth;
static struct lxslot **my_slot(void) {
    struct slots *m = pthread_getspecific(slots_key);
    if (!m) { m = calloc(1, sizeof *m); pthread_setspecific(slots_key, m); }
    return &m->s[depth];
}
#define mine (*my_slot())
static mach_port_t svc, lx_port; static pid_t lx_pid;

/* at exit: drop our right to lxrun's port (lxrun stops when none is left) and wait until it has stopped the card,
   so the card is free once this program has ended */
static uint64_t call0(uint64_t fn, uint64_t a, uint64_t b);
static void post(struct lxslot *s, struct lxcall *c);
/* at exit: the Linux side exits too (its libraries' exit handlers run: NVIDIA's driver writes its compile cache
   then), then the last right to lxrun's port goes (lxrun stops when none is left; also if the program crashed), and
   this waits until lxrun has stopped the card, so the card is free once this program has ended */
static void stop(void) {
    if (lb && lx_pid) {
        uint64_t ex = call0(lb->r.dlsym, 0, (uint64_t)"exit");
        if (ex) {
            struct lxcall c = { 0 }; c.fn = ex;
            post(&lb->s0, &c);   /* no answer comes: the Linux side ends */
            for (int i = 0; i < 1000; i++) { int st; if (waitpid(lx_pid, &st, WNOHANG) == lx_pid) return; usleep(20000); }   /* up to 20 s: stopping the card takes a few */
        }
    }
    mach_port_urefs_t refs = 0;
    if (!mach_port_get_refs(mach_task_self(), lx_port, MACH_PORT_RIGHT_SEND, &refs) && refs)
        mach_port_mod_refs(mach_task_self(), lx_port, MACH_PORT_RIGHT_SEND, -(mach_port_delta_t)refs);
    for (int i = 0; i < 200; i++) { int st; if (waitpid(lx_pid, &st, WNOHANG) == lx_pid) return; usleep(50000); }
    kill(lx_pid, SIGKILL); waitpid(lx_pid, NULL, 0);
}

/* Memory this program unmaps, or maps new, where lxrun has some of it (it keeps what the Linux side touched mapped): lxrun
   is told before the next call, or NVIDIA's libraries would go on with the old memory at an address used again. macOS's
   own system library tells of every mmap, munmap, vm_allocate and vm_deallocate through __syscall_logger (xnu,
   libsyscall: the hook malloc's stack logging uses). It runs inside those calls, malloc's too: no allocation here. */
static _Atomic(pthread_t) sharing;   /* the service thread while it puts lxrun's own memory here (SHARE) */
typedef void vm_log(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
extern vm_log *__syscall_logger; static vm_log *vm_log_next;
static _Atomic uint64_t theirs[1 << 20];      /* one bit per 2 MB: lxrun was given memory there */
#define GONE_N 4096
static struct { uint64_t lo, hi; } gone[GONE_N]; static int ngone, gone_more; static _Atomic int gone_any;
static os_unfair_lock gone_lk = OS_UNFAIR_LOCK_INIT; static pthread_mutex_t gone_send = PTHREAD_MUTEX_INITIALIZER;
static void theirs_mark(uint64_t a, uint64_t len) {
    for (uint64_t b = a >> 21; b <= (a + len - 1) >> 21; b++) if (b >> 6 < 1 << 20) atomic_fetch_or(&theirs[b >> 6], 1ull << (b & 63));
}
static int theirs_any(uint64_t lo, uint64_t hi) {
    for (uint64_t b = lo >> 21, e = (hi - 1) >> 21; b <= e && b >> 6 < 1 << 20; ) {
        uint64_t w = atomic_load(&theirs[b >> 6]); if (!w) { b = (b | 63) + 1; continue; }
        if (w >> (b & 63) & 1) return 1; b++; }
    return 0;
}
static void vm_changed(uint32_t type, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t res, uint32_t skip) {
    if (vm_log_next) vm_log_next(type, a1, a2, a3, res, skip);
    if (atomic_load(&sharing) == pthread_self()) return;
    uint64_t lo, len;   /* 32: unmapped (task, address, size), said just before it is; 16: mapped (task, size, -, address), just after */
    if (type & 32) { lo = a2; len = a3; } else if (type & 16) { lo = res; len = a2; } else return;
    if (!len || a1 != mach_task_self() || lo + len < lo || !theirs_any(lo, lo + len)) return;
    os_unfair_lock_lock(&gone_lk);
    int i = ngone - 1;
    if (i >= 0 && lo <= gone[i].hi && lo + len >= gone[i].lo) { if (lo < gone[i].lo) gone[i].lo = lo; if (lo + len > gone[i].hi) gone[i].hi = lo + len; }
    else if (ngone < GONE_N) { gone[ngone].lo = lo; gone[ngone++].hi = lo + len; }
    else { gone_more = 1; if (lo < gone[i].lo) gone[i].lo = lo; if (lo + len > gone[i].hi) gone[i].hi = lo + len; }   /* no room: the last one reaches over it */
    atomic_store(&gone_any, 1);
    os_unfair_lock_unlock(&gone_lk);
}
static void run1(struct lxslot *s, struct lxcall *c);
static void tell_gone(struct lxslot *s) {   /* on a slot of this thread's; other threads' calls wait until lxrun knows */
    pthread_mutex_lock(&gone_send);
    while (atomic_load(&gone_any)) {
        struct lxcall c = { 0 }; c.fn = LXFN_GONE;
        os_unfair_lock_lock(&gone_lk);
        c.x[8] = gone_more;
        for (int k = 0; k < 8 && ngone; k += 2) { ngone--; c.x[k] = gone[ngone].lo; c.x[k + 1] = gone[ngone].hi; }
        int left = ngone; if (!left) gone_more = 0;
        os_unfair_lock_unlock(&gone_lk);
        run1(s, &c);
        os_unfair_lock_lock(&gone_lk); if (!left && !ngone) atomic_store(&gone_any, 0); os_unfair_lock_unlock(&gone_lk);
    }
    pthread_mutex_unlock(&gone_send);
}
/* a call that is not waited for */
static void post(struct lxslot *s, struct lxcall *c) {
    s->c = *c;
    __atomic_store_n(&s->req, s->req + 1, __ATOMIC_RELEASE);
    os_sync_wake_by_address_any((void *)&s->req, 4, OS_SYNC_WAKE_BY_ADDRESS_SHARED);
}
/* this thread ends. Destructors run in up to four rounds (PTHREAD_DESTRUCTOR_ITERATIONS): this one's work is done in the third */
static void slots_end(void *v) {
    struct slots *m = v;
    if (++m->rounds < 3) { pthread_setspecific(slots_key, m); return; }
    for (int i = 0; i < JK_DEPTH; i++) {
        struct lxslot *s = m->s[i]; struct lxcall c = { 0 }; c.fn = LXFN_END;
        if (s && lb->r.user[LXREADY_ENDS] == 1 && __atomic_load_n(&s->resp, __ATOMIC_ACQUIRE) == s->req) post(s, &c);
    }
    free(m);
}
/* a callback: NVIDIA's code calling a function of this program (split.h). Made here with the Linux thread's
   registers; calls it makes into Linux go on a slot of the next depth. */
void jk_mac_invoke(struct lxcall *c);
static void callback(struct lxcb *b) {
    uint32_t q = __atomic_load_n(&b->req, __ATOMIC_ACQUIRE);
    if (depth + 1 >= JK_DEPTH) { fprintf(stderr, "Jacket: callbacks nested too deep\n"); abort(); }
    depth++; jk_mac_invoke(&b->c); depth--;
    __atomic_store_n(&b->done, q, __ATOMIC_RELEASE);
    os_sync_wake_by_address_all((void *)&b->done, 4, OS_SYNC_WAKE_BY_ADDRESS_SHARED);
}
static void *callback_thread(void *b) { callback(b); return NULL; }
/* lxrun has ended (it crashed, or was killed): the card's side of every call is gone, so this program can't go on */
static void lx_gone(void) {
    int st; if (!lx_pid || waitpid(lx_pid, &st, WNOHANG) != lx_pid) return;
    fprintf(stderr, "Jacket: the GPU side (lxrun) stopped (%s %d); this program can't go on\n",
            WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
    _exit(70);
}
static void run(struct lxslot *s, struct lxcall *c) { if (atomic_load(&gone_any)) tell_gone(s); run1(s, c); }
static void run1(struct lxslot *s, struct lxcall *c) {
    s->c = *c;
    uint32_t q = s->req + 1;
    int fast = lb->r.user[LXREADY_FAST] == 1 && s->fast;   /* the slot has the fast way's fields only then (lxcall.h) */
    __atomic_store_n(&s->req, q, __ATOMIC_SEQ_CST); __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (!fast || __atomic_load_n(&s->server_sleeps, __ATOMIC_RELAXED)) os_sync_wake_by_address_any((void *)&s->req, 4, OS_SYNC_WAKE_BY_ADDRESS_SHARED);
    for (;;) {
        uint32_t bell = __atomic_load_n(&s->bell, __ATOMIC_ACQUIRE), r = 0; int cb = 0;
        for (int i = 0; i < 20000; i++) {
            r = __atomic_load_n(&s->resp, __ATOMIC_ACQUIRE);
            cb = __atomic_load_n(&s->cb.req, __ATOMIC_ACQUIRE) != s->cb.done;
            if (r == q || cb) break;
        }
        if (r == q) break;
        if (cb) { callback(&s->cb); continue; }
        if (fast) {   /* said before the last look: the other side wakes this thread only if it reads it */
            __atomic_store_n(&s->caller_sleeps, 1, __ATOMIC_SEQ_CST); __atomic_thread_fence(__ATOMIC_SEQ_CST);
            if (__atomic_load_n(&s->resp, __ATOMIC_ACQUIRE) == q) { __atomic_store_n(&s->caller_sleeps, 0, __ATOMIC_RELEASE); break; }
        }
        if (os_sync_wait_on_address_with_timeout((void *)&s->bell, bell, 4, OS_SYNC_WAIT_ON_ADDRESS_SHARED,
                                                 OS_CLOCK_MACH_ABSOLUTE_TIME, 2000000000ull) < 0 && errno == ETIMEDOUT) lx_gone();
        if (fast) __atomic_store_n(&s->caller_sleeps, 0, __ATOMIC_RELEASE);
    }
    *c = s->c;
}
/* a call on the helper's main thread (dlsym, new_worker): few, so one lock */
static uint64_t call0(uint64_t fn, uint64_t a, uint64_t b) {
    struct lxcall c = { 0 }; c.fn = fn; c.x[0] = a; c.x[1] = b;
    pthread_mutex_lock(&slot0_lk); run(&lb->s0, &c); pthread_mutex_unlock(&slot0_lk);
    return c.x[0];
}

static struct lxslot *slot_new(void) {   /* a slot for this thread's calls, with a Linux thread serving it */
    struct lxslot *s = (struct lxslot *)call0(lb->r.new_worker, 0, 0);
    if (s && lb->r.user[LXREADY_FAST] == 1 && !getenv("JACKET_SLOW_CALLS")) s->fast = 1;
    return s;
}

/* lxrun asks for this program's memory around an address: a memory entry for up to 2 MB of the region there.
   Code pages go one 16 KB page at a time (lxrun copies them). */
extern const void *_dyld_get_shared_cache_range(size_t *);
static void *service(void *u) {
    mach_port_t self = mach_task_self(); size_t cn = 0;
    const uint64_t cache_lo = (uint64_t)_dyld_get_shared_cache_range(&cn), cache_hi = cache_lo + cn;
    for (;;) {
        struct sp_msg m;
        if (sp_recv(svc, &m, 0)) continue;
        if (!m.p.name) continue;
        if (m.kind == SP_CLAIM) {   /* lxrun wants this range at the same address in both: reserve it, share it */
            mach_vm_address_t r = m.addr; mach_port_t e = MACH_PORT_NULL;
            if (!mach_vm_allocate(self, &r, m.size, VM_FLAGS_FIXED)) {
                memory_object_size_t esz = m.size;
                if (mach_make_memory_entry_64(self, &esz, r, VM_PROT_READ | VM_PROT_WRITE | MAP_MEM_VM_SHARE, &e, MACH_PORT_NULL)) {
                    e = MACH_PORT_NULL; mach_vm_deallocate(self, r, m.size); }
            }
            sp_send(m.p.name, SP_FAULT_REPLY, e, e ? MACH_MSG_TYPE_MOVE_SEND : MACH_MSG_TYPE_COPY_SEND, m.addr, m.size, 0, e ? 3 : -1);
            mach_port_deallocate(self, m.p.name);
            continue;
        }
        if (m.kind == SP_SHARE) {   /* lxrun's memory at the same address here (pinned memory the card reaches) */
            mach_vm_address_t r = m.addr; kern_return_t k = KERN_INVALID_ARGUMENT;
            if (m.p2.name) {   /* (__syscall_logger tells of this one too: not a change, theirs already) */
                sharing = pthread_self();
                k = mach_vm_map(self, &r, m.size, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, m.p2.name, 0, FALSE,
                                VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE);
                sharing = NULL; if (!k) theirs_mark(m.addr, m.size);
                mach_port_deallocate(self, m.p2.name);
            }
            sp_send(m.p.name, SP_FAULT_REPLY, MACH_PORT_NULL, MACH_MSG_TYPE_COPY_SEND, m.addr, m.size, !k, 0);
            mach_port_deallocate(self, m.p.name);
            continue;
        }
        if (m.kind == SP_MAPS) {   /* this program's memory map, for the Linux side's /proc/self/maps */
            struct sp_range *o = (struct sp_range *)m.addr; uint64_t cap = m.size / sizeof *o, n = 0;
            mach_vm_address_t a = 0; mach_vm_size_t sz = 0;
            while (n < cap) {
                vm_region_basic_info_data_64_t info; mach_msg_type_number_t cnt = VM_REGION_BASIC_INFO_COUNT_64; mach_port_t obj;
                if (mach_vm_region(self, &a, &sz, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &cnt, &obj)) break;
                o[n].lo = a; o[n].hi = a + sz; o[n].prot = info.protection; n++; a += sz;
            }
            sp_send(m.p.name, SP_FAULT_REPLY, MACH_PORT_NULL, MACH_MSG_TYPE_COPY_SEND, 0, 0, n, 0);
            mach_port_deallocate(self, m.p.name);
            continue;
        }
        if (m.kind == SP_CALL) {   /* a callback from a Linux thread that isn't making a call of this program's */
            pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
            if (pthread_create(&t, &at, callback_thread, (void *)m.addr)) callback((struct lxcb *)m.addr);
            pthread_attr_destroy(&at); mach_port_deallocate(self, m.p.name);
            continue;
        }
        if (m.kind != SP_FAULT) continue;
        theirs_mark(m.addr & ~0x1fffffull, 0x200000);   /* before it is looked at: vm_changed */
        mach_vm_address_t a = m.addr; mach_vm_size_t sz = 0; vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t cnt = VM_REGION_BASIC_INFO_COUNT_64; mach_port_t obj;
        mach_port_t e = MACH_PORT_NULL; uint64_t lo = 0, hi = 0; int prot = -1, view = 0;
        if (!mach_vm_region(self, &a, &sz, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &cnt, &obj) &&
            a <= m.addr && (info.protection & VM_PROT_READ)) {
            uint64_t pg = vm_page_size;
            if (info.protection & VM_PROT_EXECUTE) { lo = m.addr & ~(pg - 1); hi = lo + pg; }
            else {
                lo = m.addr & ~0x1fffffull; hi = lo + 0x200000;
                if (lo < a) lo = a;
                if (hi > a + sz) hi = a + sz;
            }
            memory_object_size_t esz = hi - lo; const uint64_t whole = esz;
            int want = (info.protection & VM_PROT_WRITE) && !(info.protection & VM_PROT_EXECUTE) ? VM_PROT_READ | VM_PROT_WRITE : VM_PROT_READ;
            /* read-only now, but it may be made writable and changed later (mprotect): handed over as a view that could be
               written, so lxrun can share it instead of copying it. Not macOS's own libraries (their shared cache) */
            if (want == VM_PROT_READ && !(info.protection & VM_PROT_EXECUTE) && (info.max_protection & VM_PROT_WRITE) && !(lo < cache_hi && hi > cache_lo)) {
                mach_vm_address_t v = 0; vm_prot_t cur, max;
                sharing = pthread_self();   /* vm_changed: the view is not the program's memory */
                if (!mach_vm_remap(self, &v, esz, 0, VM_FLAGS_ANYWHERE, self, lo, FALSE, &cur, &max, VM_INHERIT_NONE)) {
                    if (mach_vm_protect(self, v, esz, FALSE, VM_PROT_READ | VM_PROT_WRITE) ||
                        mach_make_memory_entry_64(self, &esz, v, VM_PROT_READ | VM_PROT_WRITE | MAP_MEM_VM_SHARE, &e, MACH_PORT_NULL)) { e = MACH_PORT_NULL; esz = whole; }
                    else { view = 1; prot = info.protection; hi = lo + esz; }
                    mach_vm_deallocate(self, v, whole);
                }
                sharing = NULL;
            }
            if (view) ;
            else if (!mach_make_memory_entry_64(self, &esz, lo, want | MAP_MEM_VM_SHARE, &e, MACH_PORT_NULL)) { prot = info.protection; hi = lo + esz; }
            else e = MACH_PORT_NULL;
        }
        if (getenv("JACKET_TRACE"))
            fprintf(stderr, "Jacket: shared %llx: region %llx+%llx prot %d -> %llx+%llx%s\n", (unsigned long long)m.addr,
                    (unsigned long long)a, (unsigned long long)sz, info.protection, (unsigned long long)lo,
                    (unsigned long long)(hi - lo), e ? "" : " (refused)");
        sp_send(m.p.name, SP_FAULT_REPLY, e, e ? MACH_MSG_TYPE_MOVE_SEND : MACH_MSG_TYPE_COPY_SEND, lo, hi - lo, view, prot);
        mach_port_deallocate(self, m.p.name);
    }
    return NULL;
}

static void boot(void) {
    const char *root = getenv("JACKET_ROOT"), *libs = getenv("JACKET_LIBS"), *lx = getenv("JACKET_LXRUN");
    char here[1100] = "", lxp[1100], rootp[1200];
    /* this library's own folder; a link to it (Jacket puts one beside the builds it installs into an app) counts as
       the file it points to, so root/ and lxrun are found in Jacket's runtime folder */
    { Dl_info di; if (dladdr((void *)boot, &di) && di.dli_fname) {
        char real[PATH_MAX]; snprintf(here, sizeof here, "%s", realpath(di.dli_fname, real) ? real : di.dli_fname);
        char *sl = strrchr(here, '/'); if (sl) *sl = 0; } }
    if (!root) {
        snprintf(rootp, sizeof rootp, "%s/root", here); root = rootp;   /* as Jacket installs it */
        /* a forwarder elsewhere (the SDK's lib/, or one shipped with a program): the user's own Jacket folder */
        const char *home = getenv("HOME");
        if (access(root, F_OK) && home) {
            snprintf(here, sizeof here, "%s/Library/Application Support/Jacket/runtime", home);
            snprintf(rootp, sizeof rootp, "%s/root", here);
        }
    }
    if (access(root, F_OK)) { fprintf(stderr, "Jacket: nothing at %s: install Jacket and start the GPU in it once (or set JACKET_ROOT)\n", root); return; }
    char all[4096]; snprintf(all, sizeof all, "%s%s%s", libs ? libs : "", libs && *first_libs ? ":" : "", first_libs);
    libs = all;
    if (!lx) { snprintf(lxp, sizeof lxp, "%s/lxrun", here); lx = lxp; }
    /* lxrun's command line and environment (this program's own environment is left as it is) */
    char ld[4096]; snprintf(ld, sizeof ld, "%s/usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1", root);
    char *l = strdup(libs); int n = 3; for (char *c = l; *c; c++) if (*c == ':') n++;
    char **argv = calloc(n + 2, sizeof *argv); int k = 0;
    argv[k++] = (char *)lx; argv[k++] = ld; argv[k++] = "/usr/local/bin/jacket-host";
    for (char *t = strtok(l, ":"); t; t = strtok(NULL, ":")) argv[k++] = t;
    int ne = 0; while (environ[ne]) ne++;
    char **envp = calloc(2 * ne + 7, sizeof *envp); int ei = 0;
    for (int i = 0; i < ne; i++) envp[ei++] = environ[i];
    /* the program's settings for NVIDIA's libraries (CUDA_VISIBLE_DEVICES, CUBLAS_WORKSPACE_CONFIG, CUDNN_LOGINFO_DBG ...):
       the Linux side sees only names that start with LX_. One the user gave as LX_... already stays */
    static const char *const own[] = { "CUDA_", "CUBLAS_", "CUDNN_", "CUFFT_", "CUSPARSE_", "CUSOLVER_", "CUPTI_", "NVRTC_", "NVIDIA_" };
    for (int i = 0; i < ne; i++) for (size_t j = 0; j < sizeof own / sizeof *own; j++) {
        if (strncmp(environ[i], own[j], strlen(own[j]))) continue;
        const char *eq = strchr(environ[i], '='); size_t l = strlen(environ[i]); char *v = malloc(l + 4);
        if (!eq || !v) { free(v); continue; }
        memcpy(v, "LX_", 3); memcpy(v + 3, environ[i], l + 1);
        v[3 + (eq - environ[i])] = 0; int has = getenv(v) != NULL; v[3 + (eq - environ[i])] = '=';
        if (has) free(v); else envp[ei++] = v;
    }
    envp[ei++] = "LXRUN_CLIENT=1";
    char rootv[4200]; snprintf(rootv, sizeof rootv, "LXRUN_ROOT=%s", root); if (!getenv("LXRUN_ROOT")) envp[ei++] = rootv;
    char vd[1200]; snprintf(vd, sizeof vd, "LXRUN_VDSO=%s/vdso.so", here); if (!getenv("LXRUN_VDSO")) envp[ei++] = vd;
    /* macOS sets this for every program of a login; without it (env -i, some services) CoreFoundation in lxrun looks the user up through
       a system service, which lxrun can't reach (its bootstrap port is ours), and it never answers */
    char cf[64]; snprintf(cf, sizeof cf, "__CF_USER_TEXT_ENCODING=0x%X:0x0:0x0", getuid()); if (!getenv("__CF_USER_TEXT_ENCODING")) envp[ei++] = cf;
    char fw[1200]; snprintf(fw, sizeof fw, "JACKET_FIRMWARE=%s/firmware", here); if (!getenv("JACKET_FIRMWARE")) envp[ei++] = fw;
    /* NVIDIA's pip-installed libraries beside the first library that called (nv_dirs): the Linux side's library
       path, so they find each other as on Linux */
    static char ldp[8400]; char nvd[8192]; nv_dirs(first_table, nvd, sizeof nvd);
    if (*nvd) { const char *old = getenv("LX_LD_LIBRARY_PATH"); snprintf(ldp, sizeof ldp, "LX_LD_LIBRARY_PATH=%s%s%s", nvd, old ? ":" : "", old ? old : "");
        for (int i = 0; i < ei; i++) if (!strncmp(envp[i], "LX_LD_LIBRARY_PATH=", 19)) envp[i] = ldp;
        if (!old) envp[ei++] = ldp;
        if (getenv("JACKET_TRACE")) fprintf(stderr, "Jacket: NVIDIA's libraries from %s\n", nvd); }

    mach_port_t self = mach_task_self(), rp, lxp_port;
    mach_port_allocate(self, MACH_PORT_RIGHT_RECEIVE, &rp); mach_port_insert_right(self, rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    posix_spawnattr_t at; posix_spawnattr_init(&at); posix_spawnattr_setspecialport_np(&at, rp, TASK_BOOTSTRAP_PORT);
    pid_t pid;
    if (posix_spawn(&pid, lx, NULL, &at, argv, envp)) { perror("Jacket: can't start lxrun"); return; }
    posix_spawnattr_destroy(&at);
    struct sp_msg m;
    if (sp_recv(rp, &m, 30000) || m.kind != SP_HELLO) { fprintf(stderr, "Jacket: lxrun did not answer\n"); kill(pid, SIGTERM); return; }
    lxp_port = m.p.name;
    sp_send(lxp_port, SP_BOOTSTRAP, bootstrap_port, MACH_MSG_TYPE_COPY_SEND, 0, 0, 0, 0);
    /* the shared region: somewhere free here that is also free in lxrun */
    mach_vm_address_t hint = SP_REGION_HINT; int ok = 0;
    for (int tries = 0; tries < 8 && !ok; tries++, hint += SP_REGION_SIZE / 4) {
        mach_vm_address_t r = hint;
        if (mach_vm_allocate(self, &r, SP_REGION_SIZE, VM_FLAGS_FIXED) && (r = 0, mach_vm_allocate(self, &r, SP_REGION_SIZE, VM_FLAGS_ANYWHERE))) continue;
        memory_object_size_t sz = SP_REGION_SIZE; mach_port_t e;
        if (mach_make_memory_entry_64(self, &sz, r, VM_PROT_READ | VM_PROT_WRITE | MAP_MEM_VM_SHARE, &e, MACH_PORT_NULL)) { mach_vm_deallocate(self, r, SP_REGION_SIZE); continue; }
        sp_send(lxp_port, SP_REGION, e, MACH_MSG_TYPE_MOVE_SEND, r, sz, 0, 0);
        if (sp_recv(rp, &m, 30000) || m.kind != SP_REGION_OK) break;
        if (m.val) ok = 1; else mach_vm_deallocate(self, r, SP_REGION_SIZE);
    }
    if (!ok) { fprintf(stderr, "Jacket: no address space to share with lxrun\n"); kill(pid, SIGTERM); return; }
    mach_port_allocate(self, MACH_PORT_RIGHT_RECEIVE, &svc);
    sp_send(lxp_port, SP_SERVICE, svc, MACH_MSG_TYPE_MAKE_SEND, 0, 0, 0, 0);
    pthread_t t; pthread_create(&t, NULL, service, NULL); pthread_detach(t);
    for (;;) {   /* the card starts and the libraries load: wait, as long as lxrun lives */
        kern_return_t kr = sp_recv(rp, &m, 1000);
        if (!kr && m.kind == SP_READY) break;
        int st; if (kr == MACH_RCV_TIMED_OUT && waitpid(pid, &st, WNOHANG) == pid) { fprintf(stderr, "Jacket: the Linux side did not start\n"); return; }
    }
    lb = (struct lxboot *)m.addr;
    vm_log_next = __syscall_logger; __syscall_logger = vm_changed;
    { struct lxcall c = { 0 }; c.fn = LXFN_NOPIN; pthread_mutex_lock(&slot0_lk); run(&lb->s0, &c); pthread_mutex_unlock(&slot0_lk); }   /* the driver's shortcut for big copies: a crash, then a window that filled up (2026-12-22) */
    lx_port = lxp_port; lx_pid = pid; atexit(stop);
}

/* a Linux function by name, called with up to three arguments (the forwarder's own few calls) */
static uint64_t lx_call3(const char *name, uint64_t a, uint64_t b, uint64_t c3) {
    static uint64_t drv;   /* NVIDIA's driver library: the runtime loads it only later */
    if (!drv) drv = call0(lb->r.dlopen, (uint64_t)"libcuda.so.1", 2 /* RTLD_NOW */);
    uint64_t fn = drv ? call0(lb->r.dlsym, drv, (uint64_t)name) : 0;
    if (!fn) return ~0ull;
    if (!mine) mine = slot_new();
    struct lxcall c = { 0 }; c.fn = fn; c.x[0] = a; c.x[1] = b; c.x[2] = c3;
    run(mine, &c); return (uint32_t)c.x[0];   /* the driver API's results are 32-bit */
}
/* the cards' compute capability (major * 10 + minor), the same on all of them; 0 if they differ or can't be read.
   Through NVIDIA's driver API (attribute numbers 75 and 76: NVIDIA's public driver API docs). */
static int card_arch(void) {
    static int arch = -1; if (arch >= 0) return arch;
    int n = 0, a = 0;
    if (lx_call3("cuInit", 0, 0, 0) || lx_call3("cuDeviceGetCount", (uint64_t)&n, 0, 0) || n < 1) return arch = 0;
    for (int d = 0; d < n; d++) {
        int dev = 0, ma = 0, mi = 0;
        if (lx_call3("cuDeviceGet", (uint64_t)&dev, d, 0) || lx_call3("cuDeviceGetAttribute", (uint64_t)&ma, 75, dev) ||
            lx_call3("cuDeviceGetAttribute", (uint64_t)&mi, 76, dev)) return arch = 0;
        if (a && a != ma * 10 + mi) return arch = 0;
        a = ma * 10 + mi;
    }
    return arch = a;
}
/* __cudaRegisterFatBinary(wrapper): clang's wrapper is { int magic, version; const void *image; void *unused }
   (LLVM's clang/lib/CodeGen/CGCUDANV.cpp).
   If its image is several (images.h), NVIDIA's runtime gets a wrapper with the one for these cards. */
static void pick_image(struct lxcall *c) {
    struct wrap { int magic, version; const void *image; void *unused; } *w = (struct wrap *)c->x[0];
    if (!w || !w->image || memcmp(w->image, JK_IMAGES_MAGIC, 8)) return;
    const struct jk_images *im = w->image;
    if (im->version > JK_IMAGES_VERSION) { fprintf(stderr, "Jacket: GPU code built with a newer Jacket SDK (image format %u); update Jacket\n", im->version); return; }
    int arch = card_arch(), best = jk_pick(im, arch);
    if (best < 0) {   /* a big program registers hundreds: said once, and not when it sees no card (none, or CUDA_VISIBLE_DEVICES) */
        static int said; if (arch && !said) { said = 1; fprintf(stderr, "Jacket: no GPU code here for compute capability %d.%d\n", arch / 10, arch % 10); }
        return;
    }
    const struct jk_image *e = &im->e[best]; const void *img = (const char *)im + e->off;
    if (e->usize != e->size) {   /* inflated once; kept, as the registration is */
        void *u = malloc(e->usize); uLongf ul = e->usize;
        if (!u || uncompress(u, &ul, img, e->size) != Z_OK || ul != e->usize) { fprintf(stderr, "Jacket: GPU code damaged\n"); free(u); return; }
        img = u;
    }
    struct wrap *n = malloc(sizeof *n); *n = *w; n->image = img;   /* kept: registered for good */
    if (getenv("JACKET_TRACE")) fprintf(stderr, "Jacket: GPU code for %d.%d: %s %u\n", arch / 10, arch % 10, im->e[best].kind == JK_PTX ? "PTX" : "machine code", im->e[best].arch);
    c->x[0] = (uint64_t)n;
}
/* a table's libraries, loaded in lxrun once (lxrun starts with the first table's) */
static void load(struct jk_table *t) {
    pthread_mutex_lock(&load_lk);
    if (!t->loaded) {
        if (!mine) mine = slot_new();
        char *l = strdup(t->libs), dirs[8192], path[1600]; nv_dirs(t, dirs, sizeof dirs);
        char *sv = NULL;
        for (char *s = strtok_r(l, ":", &sv); s; s = strtok_r(NULL, ":", &sv)) {
            resolve(s, dirs, path, sizeof path);
            if (!call0(lb->r.dlopen, (uint64_t)path, 0x102 /* RTLD_NOW | RTLD_GLOBAL */)) fprintf(stderr, "Jacket: can't load %s\n", path);
        }
        free(l);
        t->reg = -1; for (int i = 0; i < t->n; i++) if (!strcmp(t->names[i], "__cudaRegisterFatBinary")) t->reg = i;
        __atomic_store_n(&t->loaded, 1, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&load_lk);
}
static void boot_first(void) { pthread_key_create(&slots_key, slots_end); boot(); }

/* Function pointers handed out by name (cuGetProcAddress*, cudaGetDriverEntryPoint*; PyTorch calls most of the
   driver this way) are Linux addresses, which the Mac can't run: each becomes a stub of the dynamic table below
   instead, one of a fixed pool in fwd.S. (Functions that take a Mac function for NVIDIA's code to call back need
   nothing here: the call comes back as a callback, split.h.) A function's kind sits in the two low bits of its
   address in fns (arm64 code is 4-byte aligned): 1 hands out pointers. */
enum { K_PLAIN, K_GETPROC };
static int kind_of(const char *n) {
    static const char *const getproc[] = { "cuGetProcAddress", "cudaGetDriverEntryPoint" };
    if (n[0] != 'c' || n[1] != 'u') return K_PLAIN;
    for (unsigned i = 0; i < sizeof getproc / sizeof *getproc; i++) if (!strncmp(n, getproc[i], strlen(getproc[i]))) return K_GETPROC;
    return K_PLAIN;
}
#define JK_DYN 4096   /* the stubs in fwd.S */
static const char *dyn_names[JK_DYN + 1];
static uint64_t dyn_fns[JK_DYN + 1];
__attribute__((visibility("hidden"))) struct jk_table jk_dyn_table = { JK_TABLE_MAGIC, JK_TABLE_VERSION, dyn_names, JK_DYN, "", dyn_fns, -2, 1 };
extern const char jk_dyn_stubs[];   /* fwd.S: 8 bytes each */
static pthread_mutex_t dyn_lk = PTHREAD_MUTEX_INITIALIZER;
static int dyn_n;
static uint64_t dyn_stub(uint64_t lx, const char *sym) {
    uint64_t r = 0;
    pthread_mutex_lock(&dyn_lk);
    for (int i = 0; i < dyn_n && !r; i++) if ((dyn_fns[i] & ~3ull) == lx) r = (uint64_t)(jk_dyn_stubs + 8 * i);
    if (!r && dyn_n < JK_DYN) {
        int i = dyn_n;
        dyn_names[i] = strdup(sym ? sym : "?");
        __atomic_store_n(&dyn_fns[i], lx | (uint64_t)kind_of(dyn_names[i]), __ATOMIC_RELEASE);
        dyn_n = i + 1; r = (uint64_t)(jk_dyn_stubs + 8 * i);
    }
    pthread_mutex_unlock(&dyn_lk);
    if (!r) fprintf(stderr, "Jacket: more than %d function pointers handed out; %s can't be called\n", JK_DYN, sym);
    return r;
}

/* Pinned (page-locked) host memory lives in the card's window (under 2 GB, the most the card reaches). A request
   the window can't take is answered here with ordinary memory instead of an error: copies from it are the
   driver's pageable ones; only a GPU kernel reading it directly can't, so a request for device-mapped memory keeps
   its error. Names, arguments and numbers from NVIDIA's public API docs (SOURCES.md). */
#define PIN_MAPPED 2   /* cudaHostAllocMapped / cudaHostRegisterMapped / CU_MEMHOSTALLOC_DEVICEMAP / CU_MEMHOSTREGISTER_DEVICEMAP */
static struct pinned { uint64_t p, len; int ours; struct pinned *next; } *pins; static pthread_mutex_t pin_lk = PTHREAD_MUTEX_INITIALIZER;
static int pin_take(uint64_t p) {   /* forget p; 1: it was ours to unmap, 2: only registered here, 0: not here */
    pthread_mutex_lock(&pin_lk); int r = 0;
    for (struct pinned **q = &pins; *q; q = &(*q)->next) if ((*q)->p == p) {
        struct pinned *f = *q; *q = f->next; r = f->ours ? 1 : 2; if (f->ours) munmap((void *)f->p, f->len); free(f); break; }
    pthread_mutex_unlock(&pin_lk); return r;
}
static void pin_keep(uint64_t p, uint64_t len, int ours) {
    struct pinned *n = malloc(sizeof *n); if (!n) return;
    n->p = p; n->len = len; n->ours = ours; pthread_mutex_lock(&pin_lk); n->next = pins; pins = n; pthread_mutex_unlock(&pin_lk);
}
/* is n one of list? A driver function's name may end in its version, _v2 ... (public docs: cuGetProcAddress, "symbol") */
static int is_name(const char *n, const char *const *list) {
    size_t l = strlen(n); if (l > 3 && n[l - 3] == '_' && n[l - 2] == 'v' && n[l - 1] >= '2' && n[l - 1] <= '9') l -= 3;
    for (; *list; list++) if (strlen(*list) == l && !memcmp(n, *list, l)) return 1;
    return 0;
}
static const char *const pin_frees[] = { "cudaFreeHost", "cuMemFreeHost", NULL },
                         *const pin_unregs[] = { "cudaHostUnregister", "cuMemHostUnregister", NULL },
                         *const pin_allocs[] = { "cudaHostAlloc", "cudaMallocHost", "cuMemHostAlloc", "cuMemAllocHost", NULL },
                         *const pin_regs[] = { "cudaHostRegister", "cuMemHostRegister", NULL };
static int pin_before(struct lxcall *c, const char *name) {   /* a free or unregister of memory answered here stays here */
    if (!name || !pins) return 0;
    if (is_name(name, pin_frees) || is_name(name, pin_unregs)) { if (pin_take(c->x[0])) { c->x[0] = 0; return 1; } }
    if (!strcmp(name, "cudaHostGetFlags") && c->x[0]) {   /* (flags out, ptr) */
        pthread_mutex_lock(&pin_lk); int here = 0; for (struct pinned *q = pins; q; q = q->next) here |= q->p == c->x[1]; pthread_mutex_unlock(&pin_lk);
        if (here) { *(unsigned *)c->x[0] = 0; c->x[0] = 0; return 1; } }
    return 0;
}
static int pin_after(const struct lxcall *in, struct lxcall *c, const char *name) {   /* refused (out of memory, not supported): answered here */
    if (!name || (c->x[0] != 2 && c->x[0] != 801)) return 0;
    if (is_name(name, pin_allocs)) {   /* (void **p, size_t len[, unsigned flags]) */
        int has_flags = !strcmp(name, "cudaHostAlloc") || !strcmp(name, "cuMemHostAlloc");
        uint64_t len = in->x[1]; if (!in->x[0] || !len || (has_flags && (in->x[2] & PIN_MAPPED))) return 0;
        void *m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); if (m == MAP_FAILED) return 0;
        pin_keep((uint64_t)m, len, 1); *(void **)in->x[0] = m;
    } else if (is_name(name, pin_regs)) {   /* (void *p, size_t len, unsigned flags) */
        if (!in->x[0] || (in->x[2] & PIN_MAPPED)) return 0;
        pin_keep(in->x[0], in->x[1], 0);
    } else return 0;
    c->x[0] = 0; return 1;
}
/* the answer when a call can't reach NVIDIA's library: 999, "unknown" in both CUDA APIs; from a function that returns
   text (cudaGetErrorString and its like; the driver's cuGetErrorString returns a code) a text, never 999 as an address */
static void unreachable(struct lxcall *c, const char *n) {
    static const char *const ends[] = { "ErrorString", "ErrorName", "StatusString", "StatusName", NULL };
    size_t l = n ? strlen(n) : 0;
    c->x[0] = 999;
    if (l > 5 && !strncmp(n, "cuGet", 5)) return;
    for (int i = 0; l && ends[i]; i++) { size_t e = strlen(ends[i]); if (l > e && !strcmp(n + l - e, ends[i])) c->x[0] = (uint64_t)"no answer from Jacket (is the GPU running?)"; }
}
__attribute__((visibility("default"))) void jk_fwd_call(struct lxcall *c, int idx, struct jk_table *t) {
    if (t->magic != JK_TABLE_MAGIC || t->version > JK_TABLE_VERSION) {   /* built with a newer SDK than this Jacket */
        static int said; if (!said++) fprintf(stderr, "Jacket: a library here was built with a newer Jacket SDK (table %s %u); update Jacket\n", t->magic == JK_TABLE_MAGIC ? "version" : "format", t->magic == JK_TABLE_MAGIC ? t->version : 0);
        unreachable(c, t->magic == JK_TABLE_MAGIC ? t->names[idx] : NULL); return;
    }
    if (!first_libs) { first_table = t; __atomic_store_n(&first_libs, t->libs, __ATOMIC_RELEASE); }
    pthread_once(&once, boot_first);
    if (!lb) { unreachable(c, t->names[idx]); return; }
    if (!__atomic_load_n(&t->loaded, __ATOMIC_ACQUIRE)) load(t);
    const char *const *lx_names = t->names;
    uint64_t fn = __atomic_load_n(&t->fns[idx], __ATOMIC_ACQUIRE);
    if (!fn) {
        fn = call0(lb->r.dlsym, 0 /* RTLD_DEFAULT */, (uint64_t)lx_names[idx]);
        if (!fn) { fprintf(stderr, "Jacket: %s is not in the loaded libraries\n", lx_names[idx]); unreachable(c, lx_names[idx]); return; }
        fn |= (uint64_t)kind_of(lx_names[idx]);
        __atomic_store_n(&t->fns[idx], fn, __ATOMIC_RELEASE);
    }
    int kind = (int)(fn & 3); fn &= ~3ull;
    uint64_t sym = c->x[0], out = c->x[1];   /* K_GETPROC: (name, void **out, ...) */
    if (!mine) mine = slot_new();
    if (idx == t->reg) pick_image(c);
    c->fn = fn;
    static int trace = -1; if (trace < 0) trace = getenv("JACKET_TRACE") != NULL;
    if (pin_before(c, lx_names[idx])) return;
    if (trace) fprintf(stderr, "Jacket: %s(%llx, %llx, %llx)\n", lx_names[idx], (unsigned long long)c->x[0], (unsigned long long)c->x[1], (unsigned long long)c->x[2]);
    struct lxcall in = *c;
    run(mine, c);
    if (pin_after(&in, c, lx_names[idx])) {
        if (trace) fprintf(stderr, "Jacket: %s: %llu bytes past the card's window, as ordinary memory\n", lx_names[idx], (unsigned long long)in.x[1]);
        if (!strncmp(lx_names[idx], "cuda", 4)) {   /* the runtime kept the error as its last one: cleared */
            uint64_t g = call0(lb->r.dlsym, 0, (uint64_t)"cudaGetLastError");
            if (g) { struct lxcall e; memset(&e, 0, sizeof e); e.fn = g; run(mine, &e); } } }
    if (kind == K_GETPROC && c->x[0] == 0 && out && *(uint64_t *)out) {
        uint64_t m = dyn_stub(*(uint64_t *)out, (const char *)sym);
        *(uint64_t *)out = m;
        if (!m) c->x[0] = 500;   /* not found, in both APIs */
    }
    if (trace) fprintf(stderr, "Jacket: %s = %lld\n", lx_names[idx], (long long)c->x[0]);
}
