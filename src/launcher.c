/* SPDX-License-Identifier: GPL-3.0-or-later */
/* pad2-spatial launcher: started by init in place of the Dolby C2 service.
 * Execs the untouched Dolby binary (copy in /odm/bin/hw) with LD_PRELOAD=libspatforce
 * added to its environment. No libc; raw syscalls (aarch64). */
#define REAL "/odm/bin/hw/vendor.dolby.media.c2@1.0-service.real"
#define PRE  "LD_PRELOAD=/odm/lib64/libspatforce.so"
static long sc3(long n, long a, long b, long c) {
    register long x8 __asm__("x8") = n;
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
}
__attribute__((noreturn, used)) void cstart(long *sp) {
    long argc = sp[0];
    char **argv = (char **)(sp + 1);
    char **envp = argv + argc + 1;
    char *env[256];
    int n = 0;
    for (char **e = envp; *e && n < 254; e++) env[n++] = *e;
    env[n++] = (char *)PRE;
    env[n] = 0;
    sc3(221, (long)REAL, (long)argv, (long)env);   /* execve */
    sc3(93, 127, 0, 0);                            /* exit(127) if execve failed */
    for (;;) {}
}
__asm__(".global _start\n_start:\n mov x0, sp\n bl cstart\n");
