// fwd.S: what every forwarded function's stub ends in (Mac arm64), in libjacket-forward.dylib. w9 holds the stub's
// index, x10 its table (table.h); x16/x17 aren't used, as the way here from another image goes through dyld's stubs.
// The arguments, as the caller left them (x0-x8, q0-q7, the first stack words), become a struct lxcall (lxcall.h)
// on this stack; jk_fwd_call runs it in Linux and leaves the result in the same struct, which goes back into x0, x1,
// q0-q3.
    .text
    .globl _jk_fwd_common
    .p2align 2
_jk_fwd_common:
    mov w13, w9
    mov x14, x10
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #352
    stp x0, x1, [sp, #8]
    stp x2, x3, [sp, #24]
    stp x4, x5, [sp, #40]
    stp x6, x7, [sp, #56]
    str x8, [sp, #72]
    stp q0, q1, [sp, #80]
    stp q2, q3, [sp, #112]
    stp q4, q5, [sp, #144]
    stp q6, q7, [sp, #176]
    mov x9, #0
    add x10, x29, #16               // the caller's stack arguments start above our frame record
    add x11, sp, #216
1:  cmp x9, #16
    b.ge 2f
    ldr x12, [x10, x9, lsl #3]
    str x12, [x11, x9, lsl #3]
    add x9, x9, #1
    b 1b
2:  mov x12, #16
    str x12, [sp, #208]
    mov x0, sp
    mov w1, w13
    mov x2, x14
    bl _jk_fwd_call
    ldp x0, x1, [sp, #8]
    ldp q0, q1, [sp, #80]
    ldp q2, q3, [sp, #112]
    mov sp, x29
    ldp x29, x30, [sp], #16
    ret

// The dynamic table's stubs (fwd.c, jk_dyn_table): function pointers handed out by name at run time. 8 bytes each.
    .globl _jk_dyn_stubs
    .private_extern _jk_dyn_stubs
    .p2align 3
_jk_dyn_stubs:
    .set jk_i, 0
    .rept 4096
    mov w9, #jk_i
    b Ljk_dyn_common
    .set jk_i, jk_i + 1
    .endr
Ljk_dyn_common:
    adrp x10, _jk_dyn_table@PAGE
    add x10, x10, _jk_dyn_table@PAGEOFF
    b _jk_fwd_common

// jk_mac_invoke: a callback (lxcall.h struct lxcb): call c->fn with the Linux thread's registers and stack words,
// store the result (x0, x1, q0-q3) back. As the Linux helper's lx_invoke; x19 keeps the call across it.
    .globl _jk_mac_invoke
    .p2align 2
_jk_mac_invoke:
    stp x29, x30, [sp, #-32]!
    mov x29, sp
    str x19, [sp, #16]
    mov x19, x0
    ldr x9, [x19, #208]             // nstack (even)
    sub sp, sp, x9, lsl #3
    mov x10, #0
1:  cmp x10, x9
    b.ge 2f
    add x11, x19, #216
    ldr x12, [x11, x10, lsl #3]
    str x12, [sp, x10, lsl #3]
    add x10, x10, #1
    b 1b
2:  ldp q0, q1, [x19, #80]
    ldp q2, q3, [x19, #112]
    ldp q4, q5, [x19, #144]
    ldp q6, q7, [x19, #176]
    ldp x0, x1, [x19, #8]
    ldp x2, x3, [x19, #24]
    ldp x4, x5, [x19, #40]
    ldp x6, x7, [x19, #56]
    ldr x8, [x19, #72]
    ldr x16, [x19, #0]
    blr x16
    stp x0, x1, [x19, #8]
    stp q0, q1, [x19, #80]
    stp q2, q3, [x19, #112]
    mov sp, x29
    ldr x19, [sp, #16]
    ldp x29, x30, [sp], #32
    ret
