/* apps/lx_sys.h - Прямые Linux x86_64 syscalls (SysV ABI, инструкция 0F 05) для тестовых Linux ELF64 бинарников. */
#ifndef LX_SYS_H
#define LX_SYS_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef long long          s64;

static inline s64 lx_sys0(u64 n) {
    s64 r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n) : "rcx", "r11", "memory");
    return r;
}
static inline s64 lx_sys1(u64 n, u64 a1) {
    s64 r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1) : "rcx", "r11", "memory");
    return r;
}
static inline s64 lx_sys2(u64 n, u64 a1, u64 a2) {
    s64 r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2) : "rcx", "r11", "memory");
    return r;
}
static inline s64 lx_sys3(u64 n, u64 a1, u64 a2, u64 a3) {
    s64 r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3) : "rcx", "r11", "memory");
    return r;
}
static inline s64 lx_sys4(u64 n, u64 a1, u64 a2, u64 a3, u64 a4) {
    s64 r;
    register u64 r10 __asm__("r10") = a4;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3), "r"(r10) : "rcx", "r11", "memory");
    return r;
}
static inline s64 lx_sys6(u64 n, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6) {
    s64 r;
    register u64 r10 __asm__("r10") = a4;
    register u64 r8  __asm__("r8")  = a5;
    register u64 r9  __asm__("r9")  = a6;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
    return r;
}

/* Порождение потока через Linux clone(56) по стандарту musl/glibc:
 * кладём (fn, arg) на вершину нового стека, дочерний поток вызывает fn(arg) и затем SYS_exit(60). */
static inline s64 lx_spawn_thread(int (*fn)(void *), void *arg, void *stack_top, u64 flags, u32 *ptid, u32 *ctid, void *tls) {
    u64 sp = ((u64)stack_top & ~15ULL) - 16ULL;
    ((u64 *)sp)[0] = (u64)fn;
    ((u64 *)sp)[1] = (u64)arg;
    s64 ret;
    register u64 r10 __asm__("r10") = (u64)ctid;
    register u64 r8  __asm__("r8")  = (u64)tls;
    __asm__ volatile(
        "movq $56, %%rax\n\t"
        "syscall\n\t"
        "testq %%rax, %%rax\n\t"
        "jnz 1f\n\t"
        /* Дочерний поток: RAX == 0, RSP == sp */
        "popq %%rax\n\t"         /* fn */
        "popq %%rdi\n\t"         /* arg (SysV arg1) */
        "xorq %%rbp, %%rbp\n\t"
        "call *%%rax\n\t"
        "movq %%rax, %%rdi\n\t"
        "movq $60, %%rax\n\t"    /* SYS_exit (только этот поток!) */
        "syscall\n\t"
        "hlt\n\t"
        "1:\n\t"
        : "=a"(ret)
        : "D"(flags), "S"(sp), "d"(ptid), "r"(r10), "r"(r8)
        : "rcx", "r11", "memory"
    );
    return ret;
}

static inline u64 lx_read_fs0(void) {
    u64 v;
    __asm__ volatile("movq %%fs:0, %0" : "=r"(v));
    return v;
}

static inline void lx_puts(const char *s) {
    u64 n = 0; while (s[n]) n++;
    lx_sys3(1, 1, (u64)s, n);
}
static inline void lx_putu(u64 v) {
    char b[24]; int i = 0;
    if (!v) b[i++] = '0';
    while (v) { b[i++] = (char)('0' + (v % 10)); v /= 10; }
    char o[24]; int k = 0;
    while (i) o[k++] = b[--i];
    lx_sys3(1, 1, (u64)o, (u64)k);
}

#endif
