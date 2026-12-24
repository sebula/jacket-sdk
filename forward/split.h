/* split.h: the pass-through across two processes. The Mac program (unsigned, untouched) and lxrun (the product's own,
 * signed with the hypervisor entitlement) talk in Mach messages to set up, then share memory:
 *
 * - The program reserves one large region and shares it (a Mach memory entry); lxrun maps it at the same address.
 *   Every allocation of the Linux side (its libraries, heaps, stacks, the call slots) is made inside it, so a
 *   pointer the Linux side hands back means the same thing in the program.
 * - When the Linux side wants memory at an address of its choosing (a driver's library may lay out its unified address
 *   space so), lxrun asks the program to reserve that range too and share it (CLAIM); it then counts as region.
 * - /proc/self/maps lists both processes' memory (MAPS), so the Linux side picks addresses free in both.
 * - Program memory the Linux side touches (arguments: buffers, strings, structs) is shared into lxrun when it is
 *   first touched: lxrun asks the program for that range (FAULT) and maps it at the same Linux address. Program code
 *   pages are copied, never mapped into the VM (macOS panics on a code page in a VM's tables).
 * - Memory a device reaches (pinned host memory: the device's window, lxdev.h) is the same pages in both: lxrun maps it at
 *   its Linux address and hands the program a memory entry to map there too (SHARE); when it goes away, lxrun
 *   puts fresh shared memory back the same way.
 * - Calls go through slots inside the region, woken with shared futexes.
 *
 * - Calls the other way (Linux code calling a function of the program: callbacks) are never run in lxrun: the
 *   jump into the program's code stops the Linux thread, and the program makes the call with its registers
 *   (struct lxcb): on the thread whose call led there (its slot's cb), else on a thread of its own (SP_CALL).
 *
 * Start: the program spawns lxrun with its bootstrap port set to a port of the program's; lxrun says HELLO there
 * with a port of its own, gets the real bootstrap port back, then REGION (until one fits both), then SERVICE (the
 * port FAULTs go to). When the Linux side is ready, lxrun sends READY with the address of a struct lxboot. lxrun
 * exits when the program's last send right to its port goes away (the program ended). */
#ifndef LXRUN_SPLIT_H
#define LXRUN_SPLIT_H
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdint.h>
#include "lxcall.h"

enum { SP_HELLO = 1, SP_BOOTSTRAP, SP_REGION, SP_REGION_OK, SP_SERVICE, SP_READY, SP_FAULT, SP_FAULT_REPLY, SP_CLAIM, SP_MAPS, SP_SHARE,
       SP_CALL };   /* SP_CALL: addr = a struct lxcb (lxcall.h) whose call the program makes on a thread of its own */
#define SP_REGION_SIZE (256ull << 30)   /* 256 GB of address space; only what is used costs memory. Placed below
                                           512 GB (SP_REGION_HINT): a GPU driver's library lays its unified addresses out
                                           there, and failed with the region at 16 TB (2026-12-17) */
#define SP_REGION_HINT 0x2000000000ull

struct sp_msg {
    mach_msg_header_t h; mach_msg_body_t b; mach_msg_port_descriptor_t p, p2;   /* p2: SHARE's memory entry */
    int32_t kind, prot;                 /* prot: VM_PROT_* of a FAULT_REPLY, -1 if there is nothing there;
                                           its val 1: read-only now, the entry could be written (share it, don't copy) */
    uint64_t addr, size, val;           /* REGION: addr, size; REGION_OK: val 1/0; READY: addr; FAULT: addr;
                                           CLAIM: addr, size (answered as a FAULT_REPLY); MAPS: addr, size of
                                           a buffer in the region the program fills with its sp_range entries,
                                           answered with val = their number; SHARE: addr, size, the entry in
                                           p2, mapped there over whatever is, answered with val 1/0 */
};
struct sp_msg_r { struct sp_msg m; mach_msg_trailer_t t; };
struct lxboot { struct lxready r; struct lxslot s0; };
struct sp_range { uint64_t lo, hi; int64_t prot; };

static inline kern_return_t sp_send2(mach_port_t to, int kind, mach_port_t port, mach_msg_type_name_t disp,
                                     mach_port_t port2, mach_msg_type_name_t disp2,
                                     uint64_t addr, uint64_t size, uint64_t val, int prot) {
    struct sp_msg m = { 0 };
    m.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) | MACH_MSGH_BITS_COMPLEX;
    m.h.msgh_size = sizeof m; m.h.msgh_remote_port = to;
    m.b.msgh_descriptor_count = 2; m.p.name = port; m.p.disposition = disp; m.p.type = MACH_MSG_PORT_DESCRIPTOR;
    m.p2.name = port2; m.p2.disposition = disp2; m.p2.type = MACH_MSG_PORT_DESCRIPTOR;
    m.kind = kind; m.prot = prot; m.addr = addr; m.size = size; m.val = val;
    return mach_msg(&m.h, MACH_SEND_MSG, sizeof m, 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
}
static inline kern_return_t sp_send(mach_port_t to, int kind, mach_port_t port, mach_msg_type_name_t disp,
                                    uint64_t addr, uint64_t size, uint64_t val, int prot) {
    return sp_send2(to, kind, port, disp, MACH_PORT_NULL, MACH_MSG_TYPE_COPY_SEND, addr, size, val, prot);
}
/* timeout_ms 0: wait for ever */
static inline kern_return_t sp_recv(mach_port_t on, struct sp_msg *out, unsigned timeout_ms) {
    struct sp_msg_r r = { 0 };
    kern_return_t k = mach_msg(&r.m.h, MACH_RCV_MSG | (timeout_ms ? MACH_RCV_TIMEOUT : 0), 0, sizeof r, on,
                               timeout_ms, MACH_PORT_NULL);
    if (!k) *out = r.m;
    return k;
}
#endif
