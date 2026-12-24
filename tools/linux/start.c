/* start.c: a program's start, which a Linux toolchain has in crt1.o: the C library's own entry, then main (glibc 2.34
   or later, which needs no init and fini functions from the program) */
int main(int, char **);
int __libc_start_main(int (*)(int, char **), int, char **, void (*)(void), void (*)(void), void (*)(void), void *);
__attribute__((used)) static void begin(long *sp, void (*fini)(void)) {
    __libc_start_main(main, (int)sp[0], (char **)(sp + 1), 0, 0, fini, sp);
    __builtin_trap();
}
__asm__(".globl _start\n_start:\n  mov x29, #0\n  mov x30, #0\n  mov x1, x0\n  mov x0, sp\n  b begin\n");
