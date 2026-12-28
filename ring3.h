/* ring3.h - Ядро изоляции, многопоточности и Linux x86_64 совместимости CravgOS 0.17.0:
 *  - 64-битная GDT (User Code 0x23 / User Data 0x1B) + 64-битный TSS (RSP0) + MSR SYSCALL/SYSRET
 *  - Аппаратная вытесняющая многопоточность (PIC 8259 + PIT IRQ0 100 Гц, 10 мс квант) + FXSAVE/FXRSTOR + IA32_FS_BASE
 *  - Динамический 4-уровневый VMM (PML4 -> PDPT -> PD -> PT) до 256+ МиБ (ET_EXEC + ET_DYN PIE + mmap/munmap/brk)
 *  - POSIX VFS (64 FD: TTY, RAMFS, ISO9660 streaming, pipes, BSD UDP/TCP + loopback 127.0.0.1 sockets)
 *  - Linux x86_64 syscalls: clone, futex, arch_prctl, getdents64, openat/stat/fstat/lseek, poll/select, socket/bind/sendto/recvfrom, getrandom
 */
#ifndef RING3_H
#define RING3_H

#ifndef XBSS
#define XBSS
#endif

/* Флаги PTE x86_64 */
#define PTE_P  0x001ULL
#define PTE_W  0x002ULL
#define PTE_U  0x004ULL
#define PTE_PS 0x080ULL

/* Диапазоны пользовательского виртуального адресного пространства (canonical lower half) */
#define R3_USER_BASE   0x00400000ULL
#define R3_USER_LIMIT  0x00007FFFFFFFFFFFULL
#define R3_PIE_BASE    0x0000555555554000ULL
#define R3_MMAP_BASE   0x00007F0000000000ULL
#define R3_MMAP_LIMIT  0x00007F7EFFFFFFFFULL
#define R3_TLS_BASE    0x00007F7F00000000ULL
#define R3_SO_BASE       0x00007F8000000000ULL
#define R3_SHIM_BASE     0x00007FE000000000ULL
#define R3_SHIM_STR_BASE (R3_SHIM_BASE + 0x4000ULL)
#define R3_STACK_TOP     0x00007FFFFFF00000ULL
#define R3_STACK_PAGES 128u
#define R3_BRK_BASE    0x00600000ULL
#define R3_BRK_MAX_OFF 0x10000000ULL  /* до 256 МиБ на brk */

#define R3_MAX_THREADS 16
#define R3_MAX_FDS     64
#define R3_MAX_SOCKS   16
#define R3_MAX_PIPES   8
#define R3_MAX_SO      24

/* Динамические теги и релокации ELF64 (x86_64) */
#define LX_PT_TLS       7u
#define LX_DT_NEEDED    1
#define LX_DT_PLTRELSZ  2
#define LX_DT_HASH      4
#define LX_DT_STRTAB    5
#define LX_DT_SYMTAB    6
#define LX_DT_STRSZ     10
#define LX_DT_SYMENT    11
#define LX_DT_JMPREL    23
#define LX_DT_GNU_HASH  0x6ffffef5LL
#define LX_R_X86_64_64        1u
#define LX_R_X86_64_COPY      5u
#define LX_R_X86_64_GLOB_DAT  6u
#define LX_R_X86_64_JUMP_SLOT 7u

struct r3_elf64_sym {
    u32 st_name;
    u8  st_info;
    u8  st_other;
    u16 st_shndx;
    u64 st_value;
    u64 st_size;
};

struct r3_so {
    int used;
    int is_virtual;
    char name[64];
    u64 base;
    u64 symtab_va;
    u64 strtab_va;
    u64 strsz;
    u32 nsyms;
    u64 hash_va;
    u32 hash_nbuckets;
    u32 hash_nchains;
};
struct r3_sdl_state;
struct r3_gl_state;
#define R3_UDP_QCAP    16
#define R3_UDP_PKTMAX  1472
#define R3_PIPE_SZ     4096

/* Linux x86_64 syscall numbers */
#define LX_SYS_read            0
#define LX_SYS_write           1
#define LX_SYS_open            2
#define LX_SYS_close           3
#define LX_SYS_stat            4
#define LX_SYS_fstat           5
#define LX_SYS_lstat           6
#define LX_SYS_poll            7
#define LX_SYS_lseek           8
#define LX_SYS_mmap            9
#define LX_SYS_mprotect        10
#define LX_SYS_munmap          11
#define LX_SYS_brk             12
#define LX_SYS_rt_sigaction    13
#define LX_SYS_rt_sigprocmask  14
#define LX_SYS_ioctl           16
#define LX_SYS_pread64         17
#define LX_SYS_pwrite64        18
#define LX_SYS_readv           19
#define LX_SYS_writev          20
#define LX_SYS_access          21
#define LX_SYS_pipe            22
#define LX_SYS_select          23
#define LX_SYS_sched_yield     24
#define LX_SYS_mremap          25
#define LX_SYS_dup             32
#define LX_SYS_dup2            33
#define LX_SYS_nanosleep       35
#define LX_SYS_getpid          39
#define LX_SYS_socket          41
#define LX_SYS_connect         42
#define LX_SYS_accept          43
#define LX_SYS_sendto          44
#define LX_SYS_recvfrom        45
#define LX_SYS_sendmsg         46
#define LX_SYS_recvmsg         47
#define LX_SYS_shutdown        48
#define LX_SYS_bind            49
#define LX_SYS_listen          50
#define LX_SYS_getsockname     51
#define LX_SYS_getpeername     52
#define LX_SYS_socketpair      53
#define LX_SYS_setsockopt      54
#define LX_SYS_getsockopt      55
#define LX_SYS_clone           56
#define LX_SYS_exit            60
#define LX_SYS_kill            62
#define LX_SYS_uname           63
#define LX_SYS_fcntl           72
#define LX_SYS_flock           73
#define LX_SYS_fsync           74
#define LX_SYS_fdatasync       75
#define LX_SYS_ftruncate       77
#define LX_SYS_getcwd          79
#define LX_SYS_chdir           80
#define LX_SYS_rename          82
#define LX_SYS_mkdir           83
#define LX_SYS_rmdir           84
#define LX_SYS_unlink          87
#define LX_SYS_readlink        89
#define LX_SYS_chmod           90
#define LX_SYS_fchmod          91
#define LX_SYS_chown           92
#define LX_SYS_fchown          93
#define LX_SYS_lchown          94
#define LX_SYS_umask           95
#define LX_SYS_gettimeofday    96
#define LX_SYS_getrlimit       97
#define LX_SYS_sysinfo         99
#define LX_SYS_getuid          102
#define LX_SYS_getgid          104
#define LX_SYS_geteuid         107
#define LX_SYS_getegid         108
#define LX_SYS_setpgid         109
#define LX_SYS_getppid         110
#define LX_SYS_setsid          112
#define LX_SYS_sigaltstack     131
#define LX_SYS_prctl           157
#define LX_SYS_arch_prctl      158
#define LX_SYS_gettid          186
#define LX_SYS_tkill           200
#define LX_SYS_futex           202
#define LX_SYS_sched_getaff    204
#define LX_SYS_getdents64      217
#define LX_SYS_set_tid_address 218
#define LX_SYS_fadvise64       221
#define LX_SYS_clock_gettime   228
#define LX_SYS_clock_getres    229
#define LX_SYS_clock_nanosleep 230
#define LX_SYS_exit_group      231
#define LX_SYS_tgkill          234
#define LX_SYS_openat          257
#define LX_SYS_mkdirat         258
#define LX_SYS_newfstatat      262
#define LX_SYS_unlinkat        263
#define LX_SYS_readlinkat      267
#define LX_SYS_faccessat       269
#define LX_SYS_ppoll           271
#define LX_SYS_utimensat       280
#define LX_SYS_fallocate       285
#define LX_SYS_accept4         288
#define LX_SYS_dup3            292
#define LX_SYS_pipe2           293
#define LX_SYS_prlimit64       302
#define LX_SYS_getrandom       318

/* Linux errno (отрицательные возвращаемые значения) */
#define LX_ENOENT       2
#define LX_ESRCH        3
#define LX_EINTR        4
#define LX_EIO          5
#define LX_EBADF        9
#define LX_EAGAIN       11
#define LX_ENOMEM       12
#define LX_EACCES       13
#define LX_EFAULT       14
#define LX_EEXIST       17
#define LX_ENOTDIR      20
#define LX_EISDIR       21
#define LX_EINVAL       22
#define LX_EMFILE       24
#define LX_ENOTTY       25
#define LX_EPIPE        32
#define LX_ENOSYS       38
#define LX_ENOTSOCK     88
#define LX_EAFNOSUPPORT 97
#define LX_EADDRINUSE   98
#define LX_ECONNREFUSED 111
#define LX_ETIMEDOUT    110

/* Совместимость со старым struct syscall_frame (test_v016) */
struct syscall_frame {
    u64 rax, rdi, rsi, rdx, r10, r8, r9;
    u64 rbx, rbp, r12, r13, r14, r15;
    u64 rip, rflags;
};

/* Полный кадр прерывания / syscall, совпадающий с ring3_asm.inc */
struct r3_trap_frame {
    u64 rax, rbx, rcx, rdx, rsi, rdi, rbp;
    u64 r8, r9, r10, r11, r12, r13, r14, r15;
    u64 rip, cs, rflags, rsp, ss;
};

#ifndef GUARD_VARS_DEFINED
static volatile int guard_active = 0;
static volatile int guard_is_exit = 0;
static volatile int guard_exit_code = 0;
static volatile u64 guard_vec = 0, guard_err = 0, guard_rip = 0, guard_cr2 = 0;
#endif
static volatile int ring3_ready = 0;

/* Состояния потока Ring 3 */
#define THR_UNUSED     0
#define THR_RUNNABLE   1
#define THR_SLEEPING   2
#define THR_FUTEX_WAIT 3
#define THR_WAIT_IO    4
#define THR_ZOMBIE     5

struct r3_thread {
    int state;
    u32 tid;
    struct r3_trap_frame ctx;
    u8  fxstate[512] __attribute__((aligned(16)));
    u64 fs_base;
    u64 clear_child_tid;
    u64 futex_addr;
    u64 wait_deadline;
    u64 sleep_until;
};

/* Типы файловых дескрипторов */
#define R3_FD_NONE     0
#define R3_FD_TTY      1
#define R3_FD_RAMFS    2
#define R3_FD_ISO      3
#define R3_FD_PIPE     4
#define R3_FD_SOCK     5
#define R3_FD_DEVNULL  6
#define R3_FD_DEVURAND 7

struct r3_fd {
    u8  type;
    u8  flags;        /* bit 0: O_NONBLOCK, bit 1: is_dir, bit 2: pipe_write_end */
    u16 ref_idx;      /* индекс в fs / pipe / sock */
    u32 off;          /* текущая позиция чтения/записи или индекс getdents64 */
    u32 iso_lba;
    u32 iso_size;
    char path[128];
};

struct r3_pipe {
    int used;
    int r_refs, w_refs;
    u32 head, tail, count;
    u8  buf[R3_PIPE_SZ];
};

struct r3_udp_pkt {
    u32 src_ip;
    u16 src_port;
    u16 len;
    u8  data[R3_UDP_PKTMAX];
};

struct r3_sock {
    int used;
    int stype;        /* 2 = SOCK_DGRAM (UDP), 1 = SOCK_STREAM (TCP) */
    int bound;
    int connected;
    u32 local_ip;
    u16 local_port;
    u32 peer_ip;
    u16 peer_port;
    u32 rx_head, rx_tail, rx_cnt;
    struct r3_udp_pkt rxq[R3_UDP_QCAP];
};

struct r3_proc {
    int active;
    u32 pid;
    u32 next_tid;
    u64 *pml4;
    u64 *pdpt;        /* pdpt0 (PML4[0]) */
    u64 *pd0;         /* pd0 (0..1 GiB) */
    u32 npages;       /* число пользовательских 4 КБ страниц */
    u64 brk_base;
    u64 brk_cur;
    u64 mmap_next;
    u32 next_ephem_port;
    int cur_thr;
    int n_threads;
    u32 irq_switches;
    u32 syscalls_cnt;
    u64 tls_src_va;
    u64 tls_filesz;
    u64 tls_memsz;
    u64 tls_fs_base;
    u32 unres_cnt;
    char unres_last[64];
    char cwd[128];
    char exe_path[128];
    struct r3_thread *threads; /* [R3_MAX_THREADS] */
    struct r3_fd     *fds;     /* [R3_MAX_FDS] */
    struct r3_sock   *socks;   /* [R3_MAX_SOCKS] */
    struct r3_pipe   *pipes;   /* [R3_MAX_PIPES] */
    struct r3_so     *sos;     /* [R3_MAX_SO] */
    struct r3_sdl_state *sdl;  /* SDL2 shim state */
    struct r3_gl_state  *gl;   /* OpenGL software rasterizer state */
};

static struct r3_proc r3_cur XBSS;
static u32 r3_next_pid = 100;

#ifndef RING3_NO_HW
extern int  guard_save(void);
extern void guard_restore(void) __attribute__((noreturn));
extern void ring3_enter(void) __attribute__((noreturn));
extern void syscall_entry(void);
extern void irq0_entry(void);
extern void irq_spurious_entry(void);
extern u64  r3_enter_cr3, r3_cur_cr3, r3_enter_rip, r3_enter_rsp, r3_enter_fs, r3_user_rsp, r3_kern_rsp;

static u8 r3_kstack[8192] __attribute__((aligned(16)));
static u8 r3_tss[104] __attribute__((aligned(16)));
static u64 r3_gdt[7] __attribute__((aligned(16)));
static u16 r3_pit_last;
static u32 r3_pit_acc;
static volatile int r3_preempt_on = 0;

static void r3_wrmsr(u32 msr, u64 val) {
    __asm__ volatile("wrmsr" : : "c"(msr), "a"((u32)val), "d"((u32)(val >> 32)));
}
static u64 r3_rdmsr(u32 msr) {
    u32 lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((u64)hi << 32) | lo;
}
static inline void r3_fxsave(void *buf) { __asm__ volatile("fxsave (%0)" :: "r"(buf) : "memory"); }
static inline void r3_fxrstor(const void *buf) { __asm__ volatile("fxrstor (%0)" :: "r"(buf) : "memory"); }

static void ring3_init(void) {
    for (unsigned i = 0; i < sizeof r3_tss; i++) r3_tss[i] = 0;
    u64 ksp = (u64)(uintptr_t)(r3_kstack + sizeof r3_kstack);
    *(u64 *)(r3_tss + 4) = ksp;
    *(u16 *)(r3_tss + 102) = (u16)sizeof r3_tss;
    r3_kern_rsp = ksp;

    r3_gdt[0] = 0;
    r3_gdt[1] = 0x00209A0000000000ULL; /* 0x08 Kernel CS */
    r3_gdt[2] = 0x0000920000000000ULL; /* 0x10 Kernel DS */
    r3_gdt[3] = 0x0000F20000000000ULL; /* 0x18 User DS (0x1B) */
    r3_gdt[4] = 0x0020FA0000000000ULL; /* 0x20 User CS (0x23) */
    u64 tb = (u64)(uintptr_t)r3_tss;
    u64 tl = (u64)(sizeof r3_tss - 1);
    r3_gdt[5] = (tl & 0xFFFFULL) | ((tb & 0xFFFFFFULL) << 16) | (0x89ULL << 40) |
                (((tl >> 16) & 0xFULL) << 48) | (((tb >> 24) & 0xFFULL) << 56);
    r3_gdt[6] = (tb >> 32);

    struct { u16 lim; u64 base; } __attribute__((packed)) gd = { sizeof r3_gdt - 1, (u64)(uintptr_t)r3_gdt };
    __asm__ volatile("lgdt %0" : : "m"(gd));
    __asm__ volatile(
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\tmovw %%ax, %%es\n\tmovw %%ax, %%ss\n\t"
        "movw $0x28, %%ax\n\t"
        "ltr %%ax\n\t" : : : "rax", "memory");

    u64 efer = r3_rdmsr(0xC0000080u);
    r3_wrmsr(0xC0000080u, efer | 1ULL);
    r3_wrmsr(0xC0000081u, (0x0010ULL << 48) | (0x0008ULL << 32));
    r3_wrmsr(0xC0000082u, (u64)(uintptr_t)syscall_entry);
    r3_wrmsr(0xC0000084u, 0x200ULL);
    ring3_ready = 1;
}

static void r3_clock_tick_poll(void) {
    if (!r3_preempt_on) { (void)now_ms(); return; }
    u16 n = pit_read();
    u32 d = (n <= r3_pit_last) ? (u32)(r3_pit_last - n) : (u32)(r3_pit_last + (11932u - n));
    r3_pit_last = n;
    r3_pit_acc += d;
    while (r3_pit_acc >= 1193u) { r3_pit_acc -= 1193u; pit_ms++; }
}

static u64 r3_now_ms_hw(void) { r3_clock_tick_poll(); return (u64)pit_ms; }
static u64 r3_now_us_hw(void) {
    r3_clock_tick_poll();
    return (u64)pit_ms * 1000ULL + ((u64)r3_pit_acc * 1000ULL) / 1193ULL;
}

static void r3_pic_start(void) {
    __asm__ volatile("cli");
    outb(0x20, 0x11); outb(0xA0, 0x11);
    outb(0x21, 0x20); outb(0xA1, 0x28);
    outb(0x21, 0x04); outb(0xA1, 0x02);
    outb(0x21, 0x01); outb(0xA1, 0x01);
    outb(0x21, 0xFE); /* размаскируем только IRQ0 (PIT) */
    outb(0xA1, 0xFF);
    outb(0x43, 0x36); /* PIT ch0: 100 Гц (квант 10 мс, делитель 11932) */
    outb(0x40, (u8)(11932u & 0xFF));
    outb(0x40, (u8)(11932u >> 8));
    r3_pit_last = pit_read();
    r3_pit_acc = 0;
    r3_preempt_on = 1;
}

static void r3_pic_stop(void) {
    __asm__ volatile("cli");
    r3_preempt_on = 0;
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
    outb(0x20, 0x20);
    pit_init();
    pit_prev = pit_read();
    pit_rem = 0;
}
#else
static u64 r3_now_ms_hw(void) { return (u64)now_ms(); }
static u64 r3_now_us_hw(void) { return now_us(); }
#endif

/* ---------- Вспомогательные функции строк и VMM ---------- */
static void r3_zero_page(void *p) {
    u64 *q = (u64 *)p;
    for (int i = 0; i < 512; i++) q[i] = 0;
}
static void r3_scpy(char *d, int cap, const char *s) {
    int i = 0;
    if (!d || cap <= 0) return;
    if (s) while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static int r3_slen(const char *s) { int n = 0; if (s) while (s[n]) n++; return n; }
static int r3_streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}
static int r3_va_ok(u64 addr, u64 len) {
    if (addr < R3_USER_BASE || addr > R3_USER_LIMIT) return 0;
    if (len > (R3_USER_LIMIT - addr + 1ULL)) return 0;
    return 1;
}

static void r3_sdl_free(struct r3_sdl_state *st);
static u64  r3_sdl_state_sizeof(void);
static void r3_gl_free(struct r3_gl_state *gl);
static u64  r3_gl_state_sizeof(void);

/* Динамический 4-уровневый VMM: PML4 -> PDPT -> PD -> PT -> 4KB Page */
static int r3_vmm_create(struct r3_proc *pr) {
    for (unsigned i = 0; i < sizeof(*pr); i++) ((u8 *)pr)[i] = 0;
    pr->pml4 = (u64 *)kmalloc_aligned(4096, 4096);
    pr->pdpt = (u64 *)kmalloc_aligned(4096, 4096);
    pr->pd0  = (u64 *)kmalloc_aligned(4096, 4096);
    u64 *pt4 = (u64 *)kmalloc_aligned(4096, 4096);
    pr->threads = (struct r3_thread *)kmalloc_aligned(R3_MAX_THREADS * sizeof(struct r3_thread), 16);
    if (pr->threads) for (u64 i = 0; i < (u64)(R3_MAX_THREADS * sizeof(struct r3_thread)); i++) ((u8 *)pr->threads)[i] = 0;
    pr->fds     = (struct r3_fd *)kcalloc(R3_MAX_FDS, sizeof(struct r3_fd));
    pr->socks   = (struct r3_sock *)kcalloc(R3_MAX_SOCKS, sizeof(struct r3_sock));
    pr->pipes   = (struct r3_pipe *)kcalloc(R3_MAX_PIPES, sizeof(struct r3_pipe));
    pr->sos     = (struct r3_so *)kcalloc(R3_MAX_SO, sizeof(struct r3_so));
    pr->sdl     = (struct r3_sdl_state *)kcalloc(1, r3_sdl_state_sizeof());
    pr->gl      = (struct r3_gl_state *)kcalloc(1, r3_gl_state_sizeof());
    if (!pr->pml4 || !pr->pdpt || !pr->pd0 || !pt4 || !pr->threads || !pr->fds || !pr->socks || !pr->pipes || !pr->sos || !pr->sdl || !pr->gl) {
        if (pt4) kfree_aligned(pt4);
        if (pr->pd0) kfree_aligned(pr->pd0);
        if (pr->pdpt) kfree_aligned(pr->pdpt);
        if (pr->pml4) kfree_aligned(pr->pml4);
        if (pr->threads) kfree_aligned(pr->threads);
        if (pr->fds) kfree(pr->fds);
        if (pr->socks) kfree(pr->socks);
        if (pr->pipes) kfree(pr->pipes);
        if (pr->sos) kfree(pr->sos);
        if (pr->sdl) kfree(pr->sdl);
        if (pr->gl) kfree(pr->gl);
        for (unsigned i = 0; i < sizeof(*pr); i++) ((u8 *)pr)[i] = 0;
        return -1;
    }
    r3_zero_page(pr->pml4); r3_zero_page(pr->pdpt); r3_zero_page(pr->pd0); r3_zero_page(pt4);

    /* PML4[0] -> pdpt0 -> pd0. Первые 4 МиБ (pd0[0..1]) supervisor-only для трамплина CR3/ring3_asm.inc */
    pr->pml4[0] = ((u64)(uintptr_t)pr->pdpt) | PTE_P | PTE_W | PTE_U;
    pr->pdpt[0] = ((u64)(uintptr_t)pr->pd0)  | PTE_P | PTE_W | PTE_U;
    pr->pd0[0]  = 0x000000ULL | PTE_P | PTE_W | PTE_PS; /* 0..2 МиБ (kernel .text/.bss/r3_kstack) */
    pr->pd0[1]  = 0x200000ULL | PTE_P | PTE_W | PTE_PS; /* 2..4 МиБ supervisor-only */
    pr->pd0[2]  = ((u64)(uintptr_t)pt4) | PTE_P | PTE_W | PTE_U; /* 4..6 МиБ user PT */

    pr->brk_base = R3_BRK_BASE;
    pr->brk_cur  = R3_BRK_BASE;
    pr->mmap_next = R3_MMAP_BASE;
    pr->next_ephem_port = 41000u;
    pr->pid = r3_next_pid++;
    pr->next_tid = pr->pid + 1;
    pr->cur_thr = 0;
    pr->n_threads = 1;
    pr->threads[0].state = THR_RUNNABLE;
    pr->threads[0].tid = pr->pid;
    r3_scpy(pr->cwd, sizeof pr->cwd, "/");
    r3_scpy(pr->exe_path, sizeof pr->exe_path, "/bin/linux_app");

    /* stdin=0, stdout=1, stderr=2 -> TTY */
    for (int i = 0; i < 3; i++) pr->fds[i].type = R3_FD_TTY;
    pr->active = 1;
    return 0;
}

static void *r3_vmm_map_page(struct r3_proc *pr, u64 va) {
    va &= ~0xFFFULL;
    if (va < R3_USER_BASE || va > R3_USER_LIMIT) return 0;
    u32 i4 = (u32)((va >> 39) & 0x1FFu);
    u32 i3 = (u32)((va >> 30) & 0x1FFu);
    u32 i2 = (u32)((va >> 21) & 0x1FFu);
    u32 i1 = (u32)((va >> 12) & 0x1FFu);
    if (i4 >= 256u) return 0;

    u64 *pdpt = 0;
    if (pr->pml4[i4] & PTE_P) pdpt = (u64 *)(uintptr_t)(pr->pml4[i4] & ~0xFFFULL);
    else {
        pdpt = (u64 *)kmalloc_aligned(4096, 4096);
        if (!pdpt) return 0;
        r3_zero_page(pdpt);
        pr->pml4[i4] = ((u64)(uintptr_t)pdpt) | PTE_P | PTE_W | PTE_U;
    }

    u64 *pd = 0;
    if (pdpt[i3] & PTE_P) pd = (u64 *)(uintptr_t)(pdpt[i3] & ~0xFFFULL);
    else {
        pd = (u64 *)kmalloc_aligned(4096, 4096);
        if (!pd) return 0;
        r3_zero_page(pd);
        pdpt[i3] = ((u64)(uintptr_t)pd) | PTE_P | PTE_W | PTE_U;
    }

    if (pd[i2] & PTE_PS) return 0; /* защищённая 2 МиБ область ядра */
    u64 *pt = 0;
    if (pd[i2] & PTE_P) pt = (u64 *)(uintptr_t)(pd[i2] & ~0xFFFULL);
    else {
        pt = (u64 *)kmalloc_aligned(4096, 4096);
        if (!pt) return 0;
        r3_zero_page(pt);
        pd[i2] = ((u64)(uintptr_t)pt) | PTE_P | PTE_W | PTE_U;
    }

    if (pt[i1] & PTE_P) return (void *)(uintptr_t)(pt[i1] & ~0xFFFULL);
    void *pg = kmalloc_aligned(4096, 4096);
    if (!pg) return 0;
    r3_zero_page(pg);
    pt[i1] = ((u64)(uintptr_t)pg) | PTE_P | PTE_W | PTE_U;
    pr->npages++;
    return pg;
}

static void *r3_vmm_translate(struct r3_proc *pr, u64 va) {
    if (!pr || !pr->pml4 || va < R3_USER_BASE || va > R3_USER_LIMIT) return 0;
    u32 i4 = (u32)((va >> 39) & 0x1FFu);
    if (i4 >= 256u || !(pr->pml4[i4] & PTE_P)) return 0;
    u64 *pdpt = (u64 *)(uintptr_t)(pr->pml4[i4] & ~0xFFFULL);
    u32 i3 = (u32)((va >> 30) & 0x1FFu);
    if (!(pdpt[i3] & PTE_P)) return 0;
    u64 *pd = (u64 *)(uintptr_t)(pdpt[i3] & ~0xFFFULL);
    u32 i2 = (u32)((va >> 21) & 0x1FFu);
    if (!(pd[i2] & PTE_P) || (pd[i2] & PTE_PS)) return 0;
    u64 *pt = (u64 *)(uintptr_t)(pd[i2] & ~0xFFFULL);
    u32 i1 = (u32)((va >> 12) & 0x1FFu);
    if (!(pt[i1] & PTE_P)) return 0;
    return (void *)(uintptr_t)((pt[i1] & ~0xFFFULL) | (va & 0xFFFULL));
}

static void r3_vmm_unmap_page(struct r3_proc *pr, u64 va) {
    va &= ~0xFFFULL;
    if (!pr || !pr->pml4 || va < R3_USER_BASE || va > R3_USER_LIMIT) return;
    u32 i4 = (u32)((va >> 39) & 0x1FFu);
    if (i4 >= 256u || !(pr->pml4[i4] & PTE_P)) return;
    u64 *pdpt = (u64 *)(uintptr_t)(pr->pml4[i4] & ~0xFFFULL);
    u32 i3 = (u32)((va >> 30) & 0x1FFu);
    if (!(pdpt[i3] & PTE_P)) return;
    u64 *pd = (u64 *)(uintptr_t)(pdpt[i3] & ~0xFFFULL);
    u32 i2 = (u32)((va >> 21) & 0x1FFu);
    if (!(pd[i2] & PTE_P) || (pd[i2] & PTE_PS)) return;
    u64 *pt = (u64 *)(uintptr_t)(pd[i2] & ~0xFFFULL);
    u32 i1 = (u32)((va >> 12) & 0x1FFu);
    if (pt[i1] & PTE_P) {
        kfree_aligned((void *)(uintptr_t)(pt[i1] & ~0xFFFULL));
        pt[i1] = 0;
        if (pr->npages > 0) pr->npages--;
    }
}

static int r3_vmm_copy_to_user(struct r3_proc *pr, u64 va, const u8 *src, u64 len) {
    u64 done = 0;
    while (done < len) {
        u64 cur = va + done;
        u8 *pg = (u8 *)r3_vmm_map_page(pr, cur);
        if (!pg) return -1;
        u64 off = cur & 0xFFFULL;
        u64 chunk = 4096ULL - off;
        if (chunk > len - done) chunk = len - done;
        for (u64 i = 0; i < chunk; i++) pg[off + i] = src ? src[done + i] : 0;
        done += chunk;
    }
    return 0;
}

/* Безопасное чтение/запись по уже отображённым страницам пользователя (без авто-аллокации) */
static int r3_copy_from_user(struct r3_proc *pr, void *dst, u64 uva, u64 len) {
    if (!len) return 0;
    if (!r3_va_ok(uva, len)) return -1;
    u8 *out = (u8 *)dst;
    u64 done = 0;
    while (done < len) {
        u64 cur = uva + done;
        u8 *p = (u8 *)r3_vmm_translate(pr, cur);
        if (!p) return -1;
        u64 chunk = 4096ULL - (cur & 0xFFFULL);
        if (chunk > len - done) chunk = len - done;
        for (u64 i = 0; i < chunk; i++) out[done + i] = p[i];
        done += chunk;
    }
    return 0;
}

static int r3_copy_to_user(struct r3_proc *pr, u64 uva, const void *src, u64 len) {
    if (!len) return 0;
    if (!r3_va_ok(uva, len)) return -1;
    const u8 *in = (const u8 *)src;
    u64 done = 0;
    while (done < len) {
        u64 cur = uva + done;
        u8 *p = (u8 *)r3_vmm_translate(pr, cur);
        if (!p) return -1;
        u64 chunk = 4096ULL - (cur & 0xFFFULL);
        if (chunk > len - done) chunk = len - done;
        for (u64 i = 0; i < chunk; i++) p[i] = in[done + i];
        done += chunk;
    }
    return 0;
}

static int r3_copy_str_from_user(struct r3_proc *pr, char *dst, int cap, u64 uva) {
    if (!dst || cap <= 0 || !r3_va_ok(uva, 1)) return -1;
    for (int i = 0; i < cap - 1; i++) {
        u8 *p = (u8 *)r3_vmm_translate(pr, uva + (u64)i);
        if (!p) return -1;
        dst[i] = (char)*p;
        if (!dst[i]) return i;
    }
    dst[cap - 1] = 0;
    return cap - 1;
}

static void r3_vmm_destroy(struct r3_proc *pr) {
    if (!pr) return;
    if (pr->pml4) {
        for (u32 i4 = 0; i4 < 256u; i4++) {
            if (!(pr->pml4[i4] & PTE_P)) continue;
            u64 *pdpt = (u64 *)(uintptr_t)(pr->pml4[i4] & ~0xFFFULL);
            for (u32 i3 = 0; i3 < 512u; i3++) {
                if (!(pdpt[i3] & PTE_P)) continue;
                u64 *pd = (u64 *)(uintptr_t)(pdpt[i3] & ~0xFFFULL);
                for (u32 i2 = 0; i2 < 512u; i2++) {
                    if (!(pd[i2] & PTE_P) || (pd[i2] & PTE_PS)) continue;
                    u64 *pt = (u64 *)(uintptr_t)(pd[i2] & ~0xFFFULL);
                    for (u32 i1 = 0; i1 < 512u; i1++) {
                        if (pt[i1] & PTE_P) kfree_aligned((void *)(uintptr_t)(pt[i1] & ~0xFFFULL));
                    }
                    kfree_aligned(pt);
                }
                kfree_aligned(pd);
            }
            kfree_aligned(pdpt);
        }
        kfree_aligned(pr->pml4);
    }
    if (pr->gl)      { r3_gl_free(pr->gl); kfree(pr->gl); }
    if (pr->sdl)     { r3_sdl_free(pr->sdl); kfree(pr->sdl); }
    if (pr->sos)     kfree(pr->sos);
    if (pr->threads) kfree_aligned(pr->threads);
    if (pr->fds)     kfree(pr->fds);
    if (pr->socks)   kfree(pr->socks);
    if (pr->pipes)   kfree(pr->pipes);
    for (unsigned i = 0; i < sizeof(*pr); i++) ((u8 *)pr)[i] = 0;
}

static u8 r3_shim_fx[512] __attribute__((aligned(16))) XBSS;
#include "sdl2_shim.h"
#include "gl_shim.h"
static u64 r3_sdl_state_sizeof(void) { return sizeof(struct r3_sdl_state); }
static u64 r3_gl_state_sizeof(void)  { return sizeof(struct r3_gl_state); }

/* ---------- Динамический загрузчик ELF64 (.so, DT_NEEDED, PLT/GOT, dlopen/dlsym) ---------- */
static int r3_substr(const char *hay, const char *ndl) {
    if (!hay || !ndl) return 0;
    int nl = r3_slen(ndl);
    for (int i = 0; hay[i]; i++) {
        int ok = 1;
        for (int j = 0; j < nl; j++) if (hay[i + j] != ndl[j]) { ok = 0; break; }
        if (ok) return 1;
    }
    return 0;
}

/* Генерирует 16-байтный трамплин в пользовательских страницах R3_SHIM_BASE для вызова shim_id из Ring 3 (до 512 слотов) */
static u64 r3_shim_trampoline(struct r3_proc *pr, u32 sid) {
    if (!pr || sid == 0 || sid >= 512u) return 0;
    u64 va = R3_SHIM_BASE + (u64)sid * 32ULL;
    u64 imm = ((u64)sid << 32) | (u64)LX_SYS_SHIM;
    u8 stub[16] = {
        0x49, 0x89, 0xCA,                               /* movq %rcx, %r10 */
        0x48, 0xB8,                                     /* movabsq $imm, %rax */
        (u8)(imm), (u8)(imm >> 8), (u8)(imm >> 16), (u8)(imm >> 24),
        (u8)(imm >> 32), (u8)(imm >> 40), (u8)(imm >> 48), (u8)(imm >> 56),
        0x0F, 0x05,                                     /* syscall */
        0xC3                                            /* ret */
    };
    if (r3_vmm_copy_to_user(pr, va, stub, sizeof stub) < 0) return 0;
    return va;
}

static u32 r3_elf_hash(const char *s) {
    u32 h = 0;
    while (*s) {
        h = (h << 4) + (u8)*s++;
        u32 g = h & 0xF0000000u;
        if (g) h ^= g >> 24;
        h &= ~g;
    }
    return h;
}

static u64 r3_so_find_sym(struct r3_proc *pr, struct r3_so *so, const char *name) {
    if (!so || !so->used || so->is_virtual || !so->symtab_va || !so->strtab_va) return 0;
    if (so->hash_va && so->hash_nbuckets > 1u && so->hash_nchains > 0) {
        u32 b = r3_elf_hash(name) % so->hash_nbuckets;
        u32 idx = 0;
        u64 bva = so->hash_va + 8ULL + (u64)b * 4ULL;
        u64 cva = so->hash_va + 8ULL + (u64)so->hash_nbuckets * 4ULL;
        if (r3_copy_from_user(pr, &idx, bva, 4) == 0) {
            for (u32 steps = 0; idx != 0 && idx < so->hash_nchains && steps < 64u; steps++) {
                struct r3_elf64_sym sym;
                if (r3_copy_from_user(pr, &sym, so->symtab_va + (u64)idx * 24ULL, 24) < 0) break;
                if (sym.st_shndx != 0 && sym.st_value != 0) {
                    char sn[96];
                    if (r3_copy_str_from_user(pr, sn, sizeof sn, so->strtab_va + sym.st_name) >= 0 && r3_streq(sn, name))
                        return so->base + sym.st_value;
                }
                if (r3_copy_from_user(pr, &idx, cva + (u64)idx * 4ULL, 4) < 0) break;
            }
            return 0;
        }
    }
    u32 max_n = so->nsyms ? so->nsyms : 256u;
    if (max_n > 2048u) max_n = 2048u;
    for (u32 i = 1; i < max_n; i++) {
        struct r3_elf64_sym sym;
        if (r3_copy_from_user(pr, &sym, so->symtab_va + (u64)i * 24ULL, 24) < 0) break;
        if (sym.st_shndx == 0 || sym.st_value == 0) continue;
        char sn[96];
        if (r3_copy_str_from_user(pr, sn, sizeof sn, so->strtab_va + sym.st_name) < 0) continue;
        if (r3_streq(sn, name)) return so->base + sym.st_value;
    }
    return 0;
}

static u64 r3_dyn_resolve_sym(struct r3_proc *pr, const char *name) {
    if (!pr || !name || !name[0]) return 0;
    if (pr->sos) {
        for (int i = 0; i < R3_MAX_SO; i++) {
            u64 v = r3_so_find_sym(pr, &pr->sos[i], name);
            if (v) return v;
        }
    }
    u32 sid = r3_shim_lookup_id(name);
    if (sid) return r3_shim_trampoline(pr, sid);
    return 0;
}

static int r3_dyn_relocate_obj(struct r3_proc *pr, u64 load_bias, u64 dyn_va, u64 dyn_sz);

static u8 *r3_load_so_bytes(const char *name, u32 *out_sz) {
    *out_sz = 0;
    char cand[3][160];
    r3_scpy(cand[0], sizeof cand[0], name);
    int k = 0; cand[1][0] = 0;
    const char *p1 = "/lib/"; while (*p1) cand[1][k++] = *p1++;
    for (int i = 0; name[i] && k < 158; i++) cand[1][k++] = name[i];
    cand[1][k] = 0;
    k = 0; cand[2][0] = 0;
    const char *p2 = "/bin/"; while (*p2) cand[2][k++] = *p2++;
    for (int i = 0; name[i] && k < 158; i++) cand[2][k++] = name[i];
    cand[2][k] = 0;
    for (int c = 0; c < 3; c++) {
        int fi = fs_resolve(cand[c]);
        if (fi >= 0 && !fsn[fi].dir && fsn[fi].size > 0 && fsdata[fi]) {
            u8 *b = (u8 *)kmalloc(fsn[fi].size);
            if (b) {
                for (u32 i = 0; i < fsn[fi].size; i++) b[i] = fsdata[fi][i];
                *out_sz = fsn[fi].size;
                return b;
            }
        }
        if (iso_present) {
            u8 *b = iso_read_alloc(cand[c], out_sz);
            if (b) return b;
        }
    }
    return 0;
}

static long long r3_dyn_dlopen(struct r3_proc *pr, const char *name) {
    if (!pr || !pr->sos || !name || !name[0]) return 0;
    /* Проверяем, не загружена ли уже */
    for (int i = 0; i < R3_MAX_SO; i++) {
        if (pr->sos[i].used && r3_streq(pr->sos[i].name, name)) return (long long)(i + 1);
    }
    int slot = -1;
    for (int i = 0; i < R3_MAX_SO; i++) if (!pr->sos[i].used) { slot = i; break; }
    if (slot < 0) return 0;

    /* Виртуальные системные библиотеки (SDL2 / OpenGL / libdl) и Ring 3 рантайм (/lib/libcravg_linux.so) */
    int is_lx_rt = (r3_substr(name, "libc.so") || r3_substr(name, "libpthread") ||
                    r3_substr(name, "libm.so") || r3_substr(name, "libcurl") || r3_substr(name, "ld-linux"));
    if (is_lx_rt) {
        /* Подгружаем единый Ring 3 Linux-рантайм /lib/libcravg_linux.so один раз на процесс (если он есть на диске) */
        int rt_loaded = 0;
        for (int i = 0; i < R3_MAX_SO; i++) {
            if (pr->sos[i].used && r3_streq(pr->sos[i].name, "/lib/libcravg_linux.so")) { rt_loaded = 1; break; }
        }
        if (!rt_loaded) (void)r3_dyn_dlopen(pr, "/lib/libcravg_linux.so");
        slot = -1;
        for (int i = 0; i < R3_MAX_SO; i++) if (!pr->sos[i].used) { slot = i; break; }
        if (slot < 0) return 0;
        pr->sos[slot].used = 1;
        pr->sos[slot].is_virtual = 1;
        r3_scpy(pr->sos[slot].name, sizeof pr->sos[slot].name, name);
        return (long long)(slot + 1);
    }
    if (r3_substr(name, "libSDL2") || r3_substr(name, "libGL") || r3_substr(name, "libEGL") ||
        r3_substr(name, "libGLES") || r3_substr(name, "libdl")) {
        pr->sos[slot].used = 1;
        pr->sos[slot].is_virtual = 1;
        r3_scpy(pr->sos[slot].name, sizeof pr->sos[slot].name, name);
        return (long long)(slot + 1);
    }

    /* Загружаем реальный ELF64 .so с RAMFS или ISO9660 */
    u32 sz = 0;
    u8 *buf = r3_load_so_bytes(name, &sz);
    if (!buf || sz < sizeof(struct elf64_ehdr)) { if (buf) kfree(buf); return 0; }
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)buf;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != ELFCLASS64 || eh->e_machine != EM_X86_64) {
        kfree(buf); return 0;
    }

    u64 base = R3_SO_BASE + (u64)slot * 0x01000000ULL;
    u64 dyn_va = 0, dyn_sz = 0;
    for (u16 i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(buf + eh->e_phoff + (u64)i * eh->e_phentsize);
        if (ph->p_type == PT_DYNAMIC) { dyn_va = base + ph->p_vaddr; dyn_sz = ph->p_memsz; continue; }
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        if (ph->p_filesz > ph->p_memsz || ph->p_offset + ph->p_filesz > sz) { kfree(buf); return 0; }
        if (r3_vmm_copy_to_user(pr, base + ph->p_vaddr, buf + ph->p_offset, ph->p_filesz) < 0 ||
            (ph->p_memsz > ph->p_filesz && r3_vmm_copy_to_user(pr, base + ph->p_vaddr + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz) < 0)) {
            kfree(buf); return 0;
        }
    }
    kfree(buf);

    struct r3_so *so = &pr->sos[slot];
    so->used = 1; so->is_virtual = 0; so->base = base;
    r3_scpy(so->name, sizeof so->name, name);

    /* Извлекаем DT_SYMTAB / DT_STRTAB / DT_HASH / DT_GNU_HASH для экспорта символов */
    if (dyn_va && dyn_sz >= 16) {
        u64 sym_v = 0, str_v = 0, hash_v = 0, gnu_hash_v = 0;
        for (u64 p = 0; p + 16 <= dyn_sz; p += 16) {
            struct elf64_dyn d;
            if (r3_copy_from_user(pr, &d, dyn_va + p, 16) < 0 || d.d_tag == DT_NULL) break;
            if (d.d_tag == LX_DT_SYMTAB) sym_v = d.d_val;
            else if (d.d_tag == LX_DT_STRTAB) str_v = d.d_val;
            else if (d.d_tag == LX_DT_STRSZ) so->strsz = d.d_val;
            else if (d.d_tag == LX_DT_HASH) hash_v = d.d_val;
            else if (d.d_tag == LX_DT_GNU_HASH) gnu_hash_v = d.d_val;
        }
        if (sym_v) so->symtab_va = (sym_v >= base) ? sym_v : (base + sym_v);
        if (str_v) so->strtab_va = (str_v >= base) ? str_v : (base + str_v);
        if (hash_v) {
            u64 hva = (hash_v >= base) ? hash_v : (base + hash_v);
            u32 hhdr[2] = {0, 0};
            if (r3_copy_from_user(pr, hhdr, hva, 8) == 0) {
                so->nsyms = hhdr[1];
                if (hhdr[0] > 0 && hhdr[0] <= 4096u && hhdr[1] > 0 && hhdr[1] <= 8192u) {
                    so->hash_va = hva;
                    so->hash_nbuckets = hhdr[0];
                    so->hash_nchains = hhdr[1];
                }
            }
        } else if (gnu_hash_v) {
            u64 gva = (gnu_hash_v >= base) ? gnu_hash_v : (base + gnu_hash_v);
            u32 gh[4] = {0, 0, 0, 0};
            if (r3_copy_from_user(pr, gh, gva, 16) == 0 && gh[0] > 0 && gh[0] <= 4096u && gh[2] <= 4096u) {
                u64 bva = gva + 16ULL + (u64)gh[2] * 8ULL;
                u64 cva = bva + (u64)gh[0] * 4ULL;
                u32 max_s = gh[1];
                for (u32 bi = 0; bi < gh[0]; bi++) {
                    u32 bv = 0;
                    if (r3_copy_from_user(pr, &bv, bva + (u64)bi * 4ULL, 4) == 0 && bv > max_s) max_s = bv;
                }
                if (max_s >= gh[1]) {
                    for (u32 guard = 0; guard < 4096u; guard++) {
                        u32 ch = 1;
                        if (r3_copy_from_user(pr, &ch, cva + (u64)(max_s - gh[1]) * 4ULL, 4) < 0) break;
                        max_s++;
                        if (ch & 1u) break;
                    }
                }
                so->nsyms = max_s;
            }
        } else if (so->strtab_va > so->symtab_va) {
            so->nsyms = (u32)((so->strtab_va - so->symtab_va) / 24ULL);
        }
        r3_dyn_relocate_obj(pr, base, dyn_va, dyn_sz);
    }
    return (long long)(slot + 1);
}

static u64 r3_dyn_dlsym(struct r3_proc *pr, long long handle, const char *sym) {
    if (!pr || !sym || !sym[0]) return 0;
    if (handle >= 1 && handle <= R3_MAX_SO && pr->sos) {
        struct r3_so *so = &pr->sos[handle - 1];
        if (so->used && !so->is_virtual) {
            u64 v = r3_so_find_sym(pr, so, sym);
            if (v) return v;
        }
    }
    return r3_dyn_resolve_sym(pr, sym);
}

static void r3_apply_rela_table(struct r3_proc *pr, u64 load_bias, u64 rva, u64 rsz, u64 rent, u64 symtab, u64 strtab) {
    if (!rva || !rsz || rent < 24) return;
    for (u64 off = 0; off + 24 <= rsz; off += rent) {
        struct elf64_rela r;
        if (r3_copy_from_user(pr, &r, rva + off, 24) < 0) break;
        u32 rtype = (u32)(r.r_info & 0xFFFFFFFFULL);
        u32 symi  = (u32)(r.r_info >> 32);
        if (rtype == R_X86_64_RELATIVE) {
            u64 val = load_bias + (u64)r.r_addend;
            r3_copy_to_user(pr, load_bias + r.r_offset, &val, 8);
        } else if (rtype == LX_R_X86_64_COPY) {
            if (!symtab || !strtab || !symi) continue;
            struct r3_elf64_sym sym;
            if (r3_copy_from_user(pr, &sym, symtab + (u64)symi * 24ULL, 24) < 0) continue;
            char sn[96];
            if (r3_copy_str_from_user(pr, sn, sizeof sn, strtab + sym.st_name) < 0) continue;
            u64 target = r3_dyn_resolve_sym(pr, sn);
            if (target) {
                u64 csz = sym.st_size ? sym.st_size : 8ULL;
                if (csz > 256ULL) csz = 256ULL;
                u8 cbuf[256];
                if (r3_copy_from_user(pr, cbuf, target, csz) == 0)
                    r3_copy_to_user(pr, load_bias + r.r_offset, cbuf, csz);
            } else if ((sym.st_info >> 4) != 2u) {
                pr->unres_cnt++;
                r3_scpy(pr->unres_last, sizeof pr->unres_last, sn);
            }
        } else if (rtype == LX_R_X86_64_GLOB_DAT || rtype == LX_R_X86_64_JUMP_SLOT || rtype == LX_R_X86_64_64) {
            if (!symtab || !strtab || !symi) continue;
            struct r3_elf64_sym sym;
            if (r3_copy_from_user(pr, &sym, symtab + (u64)symi * 24ULL, 24) < 0) continue;
            char sn[96];
            if (r3_copy_str_from_user(pr, sn, sizeof sn, strtab + sym.st_name) < 0) continue;
            u64 target = r3_dyn_resolve_sym(pr, sn);
            if (!target && sym.st_shndx != 0) target = load_bias + sym.st_value;
            if (target) {
                if (rtype == LX_R_X86_64_64) target += (u64)r.r_addend;
                r3_copy_to_user(pr, load_bias + r.r_offset, &target, 8);
            } else if ((sym.st_info >> 4) != 2u) {
                pr->unres_cnt++;
                r3_scpy(pr->unres_last, sizeof pr->unres_last, sn);
            }
        }
    }
}

static int r3_dyn_relocate_obj(struct r3_proc *pr, u64 load_bias, u64 dyn_va, u64 dyn_sz) {
    if (!dyn_va || dyn_sz < 16) return 0;
    u64 rela_off = 0, rela_sz = 0, rela_ent = 24;
    u64 jmprel = 0, pltrelsz = 0;
    u64 symtab = 0, strtab = 0;
    u64 needed[20]; int n_need = 0;

    for (u64 p = 0; p + 16 <= dyn_sz; p += 16) {
        struct elf64_dyn d;
        if (r3_copy_from_user(pr, &d, dyn_va + p, 16) < 0 || d.d_tag == DT_NULL) break;
        if (d.d_tag == DT_RELA) rela_off = d.d_val;
        else if (d.d_tag == DT_RELASZ) rela_sz = d.d_val;
        else if (d.d_tag == DT_RELAENT && d.d_val) rela_ent = d.d_val;
        else if (d.d_tag == LX_DT_JMPREL) jmprel = d.d_val;
        else if (d.d_tag == LX_DT_PLTRELSZ) pltrelsz = d.d_val;
        else if (d.d_tag == LX_DT_SYMTAB) symtab = d.d_val;
        else if (d.d_tag == LX_DT_STRTAB) strtab = d.d_val;
        else if (d.d_tag == LX_DT_NEEDED && n_need < 20) needed[n_need++] = d.d_val;
    }
    if (symtab && symtab < load_bias) symtab += load_bias;
    if (strtab && strtab < load_bias) strtab += load_bias;
    /* Сначала загружаем все DT_NEEDED зависимости */
    for (int i = 0; i < n_need && strtab; i++) {
        char lib[96];
        if (r3_copy_str_from_user(pr, lib, sizeof lib, strtab + needed[i]) >= 0) {
            r3_dyn_dlopen(pr, lib);
        }
    }
    if (rela_off && rela_sz) {
        u64 rva = (rela_off >= load_bias) ? rela_off : (load_bias + rela_off);
        r3_apply_rela_table(pr, load_bias, rva, rela_sz, rela_ent, symtab, strtab);
    }
    if (jmprel && pltrelsz) {
        u64 jva = (jmprel >= load_bias) ? jmprel : (load_bias + jmprel);
        r3_apply_rela_table(pr, load_bias, jva, pltrelsz, 24, symtab, strtab);
    }
    return 0;
}

/* ---------- Сокеты (UDP + Loopback 127.0.0.1 + NIC net.h) ---------- */
static void r3_wake_io(struct r3_proc *pr) {
    if (!pr || !pr->threads) return;
    for (int i = 0; i < R3_MAX_THREADS; i++) {
        if (pr->threads[i].state == THR_WAIT_IO) pr->threads[i].state = THR_RUNNABLE;
    }
}

static void r3_udp_deliver_to_proc(struct r3_proc *pr, u32 src_ip, u16 src_port, u16 dst_port, const u8 *d, int len) {
    if (!pr || !pr->active || !pr->socks || len < 0) return;
    if (len > R3_UDP_PKTMAX) len = R3_UDP_PKTMAX;
    for (int i = 0; i < R3_MAX_SOCKS; i++) {
        struct r3_sock *sk = &pr->socks[i];
        if (!sk->used || sk->stype != 2 || !sk->bound || sk->local_port != dst_port) continue;
        if (sk->rx_cnt < R3_UDP_QCAP) {
            struct r3_udp_pkt *p = &sk->rxq[sk->rx_tail];
            p->src_ip = src_ip;
            p->src_port = src_port;
            p->len = (u16)len;
            for (int k = 0; k < len; k++) p->data[k] = d[k];
            sk->rx_tail = (sk->rx_tail + 1u) % R3_UDP_QCAP;
            sk->rx_cnt++;
            r3_wake_io(pr);
        }
        return;
    }
}

#ifdef NET_H
static void r3_net_udp_rx(u32 src, u16 sp, u16 dp, const u8 *d, int len) {
    r3_udp_deliver_to_proc(&r3_cur, src, sp, dp, d, len);
}
#endif

static int r3_alloc_fd(struct r3_proc *pr, int min_fd) {
    for (int i = min_fd; i < R3_MAX_FDS; i++) {
        if (pr->fds[i].type == R3_FD_NONE) return i;
    }
    return -1;
}

static void r3_close_fd_slot(struct r3_proc *pr, int fd) {
    if (fd < 0 || fd >= R3_MAX_FDS) return;
    struct r3_fd *f = &pr->fds[fd];
    if (f->type == R3_FD_SOCK && f->ref_idx < R3_MAX_SOCKS) {
        int idx = f->ref_idx, refs = 0;
        for (int i = 0; i < R3_MAX_FDS; i++)
            if (i != fd && pr->fds[i].type == R3_FD_SOCK && pr->fds[i].ref_idx == idx) refs++;
        if (refs == 0) {
#ifdef NET_H
            if (pr->socks[idx].stype == 1 && pr->socks[idx].connected) tcp_close();
#endif
            pr->socks[idx].used = 0;
        }
    } else if (f->type == R3_FD_PIPE && f->ref_idx < R3_MAX_PIPES) {
        struct r3_pipe *pp = &pr->pipes[f->ref_idx];
        if (f->flags & 4u) { if (pp->w_refs > 0) pp->w_refs--; }
        else { if (pp->r_refs > 0) pp->r_refs--; }
        if (pp->r_refs <= 0 && pp->w_refs <= 0) pp->used = 0;
        r3_wake_io(pr);
    }
    for (unsigned k = 0; k < sizeof(*f); k++) ((u8 *)f)[k] = 0;
}

/* Разрешение пути относительно cwd процесса */
static void r3_norm_path(struct r3_proc *pr, const char *in, char *out, int cap) {
    char tmp[256];
    int p = 0;
    if (!in || !in[0]) { r3_scpy(out, cap, pr->cwd); return; }
    if (in[0] != '/') {
        for (int i = 0; pr->cwd[i] && p < 250; i++) tmp[p++] = pr->cwd[i];
        if (p == 0 || tmp[p - 1] != '/') tmp[p++] = '/';
    }
    for (int i = 0; in[i] && p < 254; i++) tmp[p++] = in[i];
    tmp[p] = 0;
    /* Сжимаем //, /./ и /../ */
    char segs[16][32];
    int ns = 0, i = 0;
    while (tmp[i]) {
        while (tmp[i] == '/') i++;
        if (!tmp[i]) break;
        int st = i;
        while (tmp[i] && tmp[i] != '/') i++;
        int ln = i - st;
        if (ln == 1 && tmp[st] == '.') continue;
        if (ln == 2 && tmp[st] == '.' && tmp[st + 1] == '.') { if (ns > 0) ns--; continue; }
        if (ns < 16) {
            int k = 0;
            for (; k < ln && k < 31; k++) segs[ns][k] = tmp[st + k];
            segs[ns][k] = 0;
            ns++;
        }
    }
    if (ns == 0) { r3_scpy(out, cap, "/"); return; }
    int o = 0;
    for (int s = 0; s < ns && o < cap - 2; s++) {
        out[o++] = '/';
        for (int k = 0; segs[s][k] && o < cap - 1; k++) out[o++] = segs[s][k];
    }
    out[o] = 0;
}

/* Заполнение x86_64 struct stat (144 байта) */
static void r3_fill_stat(u8 st[144], u64 ino, u32 mode, u64 size) {
    for (int i = 0; i < 144; i++) st[i] = 0;
    *(u64 *)(st + 0)  = 1ULL;           /* st_dev */
    *(u64 *)(st + 8)  = ino ? ino : 1;  /* st_ino */
    *(u64 *)(st + 16) = 1ULL;           /* st_nlink */
    *(u32 *)(st + 24) = mode;           /* st_mode */
    *(u64 *)(st + 48) = size;           /* st_size */
    *(u64 *)(st + 56) = 4096ULL;        /* st_blksize */
    *(u64 *)(st + 64) = (size + 511ULL) / 512ULL;
}

/* Потоковое чтение с ISO9660 без загрузки всего файла в память */
static int r3_iso_read_at(u32 lba, u32 fsize, u32 off, u8 *dst, u32 len) {
    if (!iso_present || off >= fsize) return 0;
    if (len > fsize - off) len = fsize - off;
    u32 done = 0;
    while (done < len) {
        u32 cur = off + done;
        u32 sec = lba + cur / ISO_SEC_SZ;
        u32 soff = cur % ISO_SEC_SZ;
        if (iso_read_sector(sec, iso_sec_buf) < 0) return -1;
        u32 chunk = ISO_SEC_SZ - soff;
        if (chunk > len - done) chunk = len - done;
        for (u32 i = 0; i < chunk; i++) dst[done + i] = iso_sec_buf[soff + i];
        done += chunk;
    }
    return (int)done;
}

/* Сбор списка записей каталога (RAMFS + ISO9660) для SYS_getdents64 */
struct r3_dent_acc {
    struct r3_proc *pr;
    u64 ubuf;
    u32 cap;
    u32 pos;
    u32 skip;
    u32 seen;
};

static int r3_dent_emit(struct r3_dent_acc *a, const char *name, u8 dtype, u64 ino) {
    if (a->seen < a->skip) { a->seen++; return 1; }
    int nlen = r3_slen(name);
    if (nlen > 60) nlen = 60;
    u16 reclen = (u16)((19 + nlen + 1 + 7) & ~7);
    if (a->pos + reclen > a->cap) return 0;
    u8 ent[96];
    for (int i = 0; i < reclen; i++) ent[i] = 0;
    *(u64 *)(ent + 0)  = ino;
    *(u64 *)(ent + 8)  = (u64)(a->seen + 1);
    *(u16 *)(ent + 16) = reclen;
    ent[18] = dtype;
    for (int i = 0; i < nlen; i++) ent[19 + i] = (u8)name[i];
    if (r3_copy_to_user(a->pr, a->ubuf + a->pos, ent, reclen) < 0) return -1;
    a->pos += reclen;
    a->seen++;
    return 1;
}

static void r3_iso_dent_cb(const char *name, u32 size, int is_dir, void *ctx) {
    (void)size;
    struct r3_dent_acc *a = (struct r3_dent_acc *)ctx;
    r3_dent_emit(a, name, is_dir ? 4u : 8u, 10000ULL + a->seen);
}

/* Открытие пути (RAMFS -> ISO9660), поддержка файлов и директорий */
static int r3_open_path(struct r3_proc *pr, const char *raw_path, int flags) {
    char path[128];
    r3_norm_path(pr, raw_path, path, sizeof path);
    int fd = r3_alloc_fd(pr, 3);
    if (fd < 0) return -LX_EMFILE;

    if (r3_streq(path, "/dev/null")) {
        pr->fds[fd].type = R3_FD_DEVNULL;
        r3_scpy(pr->fds[fd].path, sizeof pr->fds[fd].path, path);
        return fd;
    }
    if (r3_streq(path, "/dev/urandom") || r3_streq(path, "/dev/random")) {
        pr->fds[fd].type = R3_FD_DEVURAND;
        r3_scpy(pr->fds[fd].path, sizeof pr->fds[fd].path, path);
        return fd;
    }

    int fi = fs_resolve(path);
    if (fi < 0 && (flags & 0x40)) { /* O_CREAT */
        fi = fs_create(path, 0);
    }
    if (fi >= 0) {
        if ((flags & 0x200) && !fsn[fi].dir) fs_write(fi, "", 0, 0); /* O_TRUNC */
        pr->fds[fd].type = R3_FD_RAMFS;
        pr->fds[fd].ref_idx = (u16)fi;
        pr->fds[fd].off = (flags & 0x400) ? fsn[fi].size : 0; /* O_APPEND */
        pr->fds[fd].flags = (u8)((fsn[fi].dir ? 2u : 0u) | ((flags & 0x800) ? 1u : 0u));
        r3_scpy(pr->fds[fd].path, sizeof pr->fds[fd].path, path);
        return fd;
    }
    /* Пробуем ISO9660 (read-only файлы и каталоги любого размера) */
    u32 lba = 0, sz = 0; int isd = 0;
    if (iso_present && iso_stat(path, &lba, &sz, &isd) == 0) {
        pr->fds[fd].type = R3_FD_ISO;
        pr->fds[fd].iso_lba = lba;
        pr->fds[fd].iso_size = sz;
        pr->fds[fd].off = 0;
        pr->fds[fd].flags = (u8)((isd ? 2u : 0u) | ((flags & 0x800) ? 1u : 0u));
        r3_scpy(pr->fds[fd].path, sizeof pr->fds[fd].path, path);
        return fd;
    }
    return -LX_ENOENT;
}

static int r3_stat_path(struct r3_proc *pr, const char *raw_path, u8 st[144]) {
    char path[128];
    r3_norm_path(pr, raw_path, path, sizeof path);
    if (r3_streq(path, "/dev/null") || r3_streq(path, "/dev/urandom") || r3_streq(path, "/dev/random")) {
        r3_fill_stat(st, 50000ULL, 0020000u | 0666u, 0);
        return 0;
    }
    int fi = fs_resolve(path);
    if (fi >= 0) {
        r3_fill_stat(st, (u64)(fi + 1), fsn[fi].dir ? (0040000u | 0755u) : (0100000u | 0644u), fsn[fi].size);
        return 0;
    }
    u32 lba = 0, sz = 0; int isd = 0;
    if (iso_present && iso_stat(path, &lba, &sz, &isd) == 0) {
        r3_fill_stat(st, 10000ULL + lba, isd ? (0040000u | 0555u) : (0100000u | 0444u), sz);
        return 0;
    }
    return -LX_ENOENT;
}

/* ---------- Планировщик потоков Ring 3 ---------- */
static void r3_wake_timers(struct r3_proc *pr, u64 now) {
    if (!pr || !pr->threads) return;
    for (int i = 0; i < R3_MAX_THREADS; i++) {
        struct r3_thread *t = &pr->threads[i];
        if (t->state == THR_SLEEPING && now >= t->sleep_until) {
            t->state = THR_RUNNABLE;
            t->ctx.rax = 0;
        } else if (t->state == THR_FUTEX_WAIT && t->sleep_until && now >= t->sleep_until) {
            t->state = THR_RUNNABLE;
            t->ctx.rax = (u64)(-(long long)LX_ETIMEDOUT);
        } else if (t->state == THR_WAIT_IO && t->sleep_until && now >= t->sleep_until) {
            t->state = THR_RUNNABLE;
        }
    }
}

static int r3_find_next_runnable(struct r3_proc *pr) {
    for (int step = 1; step <= R3_MAX_THREADS; step++) {
        int idx = (pr->cur_thr + step) % R3_MAX_THREADS;
        if (pr->threads[idx].state == THR_RUNNABLE) return idx;
    }
    return -1;
}

static int r3_any_alive_thread(struct r3_proc *pr) {
    for (int i = 0; i < R3_MAX_THREADS; i++) {
        int st = pr->threads[i].state;
        if (st != THR_UNUSED && st != THR_ZOMBIE) return 1;
    }
    return 0;
}

static void r3_switch_thread(struct r3_proc *pr, struct r3_trap_frame *f, int save_cur) {
    int cur = pr->cur_thr;
    if (save_cur && cur >= 0 && cur < R3_MAX_THREADS) {
        pr->threads[cur].ctx = *f;
#ifndef RING3_NO_HW
        r3_fxsave(pr->threads[cur].fxstate);
#endif
    }
    int nxt = r3_find_next_runnable(pr);
#ifndef RING3_NO_HW
    while (nxt < 0) {
        if (!r3_any_alive_thread(pr)) {
            guard_is_exit = 1; guard_exit_code = 0; guard_active = 0;
            guard_restore();
        }
        u64 now = r3_now_ms_hw();
#ifdef NET_H
        net_poll();
#endif
        r3_wake_timers(pr, now);
        if (!pr->sdl || !pr->sdl->inited) {
            for (int k = 0; k < 8 && (inb(0x64) & 0x21) == 0x01; k++) {
                int kp = key_poll();
                if (kp == 3 || kp == 27 || (ctrl_ && (kp == 'c' || kp == 'C' || kbase == 'c'))) { /* Ctrl+C / Esc */
                    guard_is_exit = 1; guard_exit_code = (kp == 27) ? 0 : 130; guard_active = 0;
                    guard_restore();
                }
            }
        }
        nxt = r3_find_next_runnable(pr);
        if (nxt < 0) __asm__ volatile("pause");
    }
#endif
    if (nxt >= 0 && nxt != cur) {
        pr->cur_thr = nxt;
        *f = pr->threads[nxt].ctx;
#ifndef RING3_NO_HW
        r3_fxrstor(pr->threads[nxt].fxstate);
        r3_wrmsr(0xC0000100u, pr->threads[nxt].fs_base); /* IA32_FS_BASE */
#endif
    } else if (nxt >= 0) {
        *f = pr->threads[nxt].ctx;
    }
}

/* Проверка готовности FD для poll/select */
static short r3_fd_poll_revents(struct r3_proc *pr, int fd, short events) {
    if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) return 0x20; /* POLLNVAL */
    struct r3_fd *f = &pr->fds[fd];
    short rev = 0;
    if (f->type == R3_FD_SOCK && f->ref_idx < R3_MAX_SOCKS) {
        struct r3_sock *sk = &pr->socks[f->ref_idx];
        if (sk->stype == 2) {
            if ((events & 1) && sk->rx_cnt > 0) rev |= 1; /* POLLIN */
            if (events & 4) rev |= 4;                     /* POLLOUT */
        } else {
#ifdef NET_H
            if ((events & 1) && tcp_blen > 0) rev |= 1;
            if ((events & 4) && tcp_state == TCP_ESTAB) rev |= 4;
            if (tcp_fin || tcp_rst || tcp_state == TCP_CLOSED) rev |= 0x10; /* POLLHUP */
#endif
        }
    } else if (f->type == R3_FD_PIPE && f->ref_idx < R3_MAX_PIPES) {
        struct r3_pipe *pp = &pr->pipes[f->ref_idx];
        if (!(f->flags & 4u)) {
            if ((events & 1) && pp->count > 0) rev |= 1;
            if (pp->w_refs == 0 && pp->count == 0) rev |= 0x10;
        } else {
            if ((events & 4) && pp->count < R3_PIPE_SZ) rev |= 4;
            if (pp->r_refs == 0) rev |= 0x08;
        }
    } else if (f->type == R3_FD_TTY) {
        if (events & 4) rev |= 4;
    } else {
        if (events & 1) rev |= 1;
        if (events & 4) rev |= 4;
    }
    return rev;
}

/* Вспомогательное чтение/запись в FD */
static long long r3_fd_read(struct r3_proc *pr, int fd, u64 ubuf, u64 cnt, int use_off, u32 off_val) {
    if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) return -LX_EBADF;
    if (cnt == 0) return 0;
    if (!r3_va_ok(ubuf, cnt)) return -LX_EFAULT;
    struct r3_fd *f = &pr->fds[fd];
    if (f->type == R3_FD_DEVNULL) return 0;
    if (f->type == R3_FD_DEVURAND) {
        u8 tmp[256];
        u64 done = 0;
        static u32 r3_dev_prng = 0xC0FFEE42u;
        while (done < cnt) {
            u64 ch = cnt - done; if (ch > sizeof tmp) ch = sizeof tmp;
            for (u64 i = 0; i < ch; i++) {
                r3_dev_prng ^= r3_dev_prng << 13; r3_dev_prng ^= r3_dev_prng >> 17; r3_dev_prng ^= r3_dev_prng << 5;
#ifndef RING3_NO_HW
                r3_dev_prng ^= rdtsc32();
#endif
                tmp[i] = (u8)(r3_dev_prng & 0xFFu);
            }
            if (r3_copy_to_user(pr, ubuf + done, tmp, ch) < 0) return -LX_EFAULT;
            done += ch;
        }
        return (long long)cnt;
    }
    if (f->type == R3_FD_RAMFS) {
        int fi = f->ref_idx;
        if (fsn[fi].dir) return -LX_EISDIR;
        u32 pos = use_off ? off_val : f->off;
        u32 rem = fsn[fi].size > pos ? (fsn[fi].size - pos) : 0;
        u32 n = (u64)rem < cnt ? rem : (u32)cnt;
        if (n > 0 && r3_copy_to_user(pr, ubuf, fsdata[fi] + pos, n) < 0) return -LX_EFAULT;
        if (!use_off) f->off += n;
        return (long long)n;
    }
    if (f->type == R3_FD_ISO) {
        if (f->flags & 2u) return -LX_EISDIR;
        u32 pos = use_off ? off_val : f->off;
        u32 rem = f->iso_size > pos ? (f->iso_size - pos) : 0;
        u32 n = (u64)rem < cnt ? rem : (u32)cnt;
        u32 done = 0;
        u8 tmp[512];
        while (done < n) {
            u32 chunk = n - done; if (chunk > sizeof tmp) chunk = sizeof tmp;
            int got = r3_iso_read_at(f->iso_lba, f->iso_size, pos + done, tmp, chunk);
            if (got <= 0) break;
            if (r3_copy_to_user(pr, ubuf + done, tmp, (u64)got) < 0) return -LX_EFAULT;
            done += (u32)got;
        }
        if (!use_off) f->off += done;
        return (long long)done;
    }
    if (f->type == R3_FD_PIPE && f->ref_idx < R3_MAX_PIPES) {
        struct r3_pipe *pp = &pr->pipes[f->ref_idx];
        if (pp->count == 0) return (pp->w_refs == 0) ? 0 : -LX_EAGAIN;
        u32 n = pp->count < cnt ? pp->count : (u32)cnt;
        u8 tmp[256];
        u32 done = 0;
        while (done < n) {
            u32 chunk = n - done; if (chunk > sizeof tmp) chunk = sizeof tmp;
            for (u32 i = 0; i < chunk; i++) {
                tmp[i] = pp->buf[pp->head];
                pp->head = (pp->head + 1u) % R3_PIPE_SZ;
            }
            pp->count -= chunk;
            if (r3_copy_to_user(pr, ubuf + done, tmp, chunk) < 0) return -LX_EFAULT;
            done += chunk;
        }
        r3_wake_io(pr);
        return (long long)done;
    }
    if (f->type == R3_FD_SOCK && f->ref_idx < R3_MAX_SOCKS) {
        struct r3_sock *sk = &pr->socks[f->ref_idx];
        if (sk->stype == 2) {
            if (sk->rx_cnt == 0) return -LX_EAGAIN;
            struct r3_udp_pkt *p = &sk->rxq[sk->rx_head];
            u32 n = p->len < cnt ? p->len : (u32)cnt;
            if (n > 0 && r3_copy_to_user(pr, ubuf, p->data, n) < 0) return -LX_EFAULT;
            sk->rx_head = (sk->rx_head + 1u) % R3_UDP_QCAP;
            sk->rx_cnt--;
            return (long long)n;
        }
#ifdef NET_H
        if (sk->stype == 1) {
            net_poll();
            if (tcp_blen == 0) return (tcp_fin || tcp_rst || tcp_state == TCP_CLOSED) ? 0 : -LX_EAGAIN;
            u32 n = (u32)tcp_blen < cnt ? (u32)tcp_blen : (u32)cnt;
            if (r3_copy_to_user(pr, ubuf, tcp_buf, n) < 0) return -LX_EFAULT;
            for (int i = (int)n; i < tcp_blen; i++) tcp_buf[i - (int)n] = tcp_buf[i];
            tcp_blen -= (int)n;
            return (long long)n;
        }
#endif
    }
    return 0;
}

#if defined(GFX_H) && !defined(RING3_NO_HW)
#define R3_TTY_ROWS 24
#define R3_TTY_COLS 90
static char r3_tty_lines[R3_TTY_ROWS][R3_TTY_COLS + 1] XBSS;
static int  r3_tty_row XBSS, r3_tty_col XBSS, r3_tty_active XBSS;

static void r3_gui_tty_reset(void) {
    r3_tty_row = 0; r3_tty_col = 0; r3_tty_active = 0;
    for (int r = 0; r < R3_TTY_ROWS; r++) r3_tty_lines[r][0] = 0;
}

static void r3_gui_tty_render(struct r3_proc *pr) {
    if (!gx_ok || !gx_wm || !gx_s[0].used || !gx_s[0].px) return;
    if (pr && pr->sdl && pr->sdl->inited) return;
    int w = 740, h = 416;
    if (w > gx_w - 16) w = gx_w - 16;
    if (h > gx_h - 48) h = gx_h - 48;
    int wx = (gx_w - w) / 2, wy = (gx_h - h) / 2;
    if (wy < 28) wy = 28;
    int prev_t = gx_tgt;
    gx_target(0);
    gx_clip(0, 0, gx_w, gx_h);
    gx_fill(wx - 2, wy - 24, w + 4, h + 26, 0x2A5CAA, 255);
    gx_fill(wx - 1, wy - 23, w + 2, 22, 0x1B3B70, 255);
    char hdr[96];
    const char *p1 = "Linux Console (Ring 3) - ";
    const char *p2 = (pr && pr->exe_path[0]) ? pr->exe_path : "lxrun";
    const char *p3 = "  [Esc / Ctrl+C to stop]";
    int k = 0;
    while (*p1 && k < 94) hdr[k++] = *p1++;
    while (*p2 && k < 70) hdr[k++] = *p2++;
    while (*p3 && k < 94) hdr[k++] = *p3++;
    hdr[k] = 0;
    gx_text(wx + 8, wy - 20, hdr, k, 0xFFFFFF, 1);
    gx_fill(wx, wy, w, h, 0x0C111B, 255);
    for (int r = 0; r < R3_TTY_ROWS; r++) {
        const char *ln = r3_tty_lines[r];
        int len = r3_slen(ln);
        if (len <= 0) continue;
        u32 col = 0xD8E8FF;
        for (int i = 0; i + 2 < len; i++) {
            if (ln[i] == ' ' && ln[i + 2] == ' ') {
                if (ln[i + 1] == 'E') { col = 0xFF7B72; break; }
                if (ln[i + 1] == 'W') { col = 0xF2CC60; break; }
                if (ln[i + 1] == 'I') { col = 0x7EE787; break; }
            }
        }
        gx_text(wx + 8, wy + 6 + r * 17, ln, len, col, 1);
    }
    gx_flip(wx - 2, wy - 24, wx + w + 2, wy + h + 2);
    gx_target(prev_t);
    r3_tty_active = 1;
}

static void r3_gui_tty_putc(struct r3_proc *pr, char c) {
    if (!gx_ok || !gx_wm || (pr && pr->sdl && pr->sdl->inited)) return;
    if (c == '\r') return;
    if (c == '\n') {
        r3_tty_lines[r3_tty_row][r3_tty_col] = 0;
        r3_tty_col = 0;
        if (r3_tty_row < R3_TTY_ROWS - 1) r3_tty_row++;
        else {
            for (int r = 0; r < R3_TTY_ROWS - 1; r++) {
                for (int i = 0; i <= R3_TTY_COLS; i++) r3_tty_lines[r][i] = r3_tty_lines[r + 1][i];
            }
            r3_tty_lines[R3_TTY_ROWS - 1][0] = 0;
        }
        r3_gui_tty_render(pr);
        return;
    }
    if ((u8)c < 32) return;
    if (r3_tty_col >= R3_TTY_COLS) {
        r3_tty_lines[r3_tty_row][R3_TTY_COLS] = 0;
        r3_tty_col = 0;
        if (r3_tty_row < R3_TTY_ROWS - 1) r3_tty_row++;
        else {
            for (int r = 0; r < R3_TTY_ROWS - 1; r++) {
                for (int i = 0; i <= R3_TTY_COLS; i++) r3_tty_lines[r][i] = r3_tty_lines[r + 1][i];
            }
            r3_tty_lines[R3_TTY_ROWS - 1][0] = 0;
        }
    }
    r3_tty_lines[r3_tty_row][r3_tty_col++] = c;
    r3_tty_lines[r3_tty_row][r3_tty_col] = 0;
}
#endif

static long long r3_fd_write(struct r3_proc *pr, int fd, u64 ubuf, u64 cnt, int use_off, u32 off_val) {
    if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) return -LX_EBADF;
    if (cnt == 0) return 0;
    if (!r3_va_ok(ubuf, cnt)) return -LX_EFAULT;
    struct r3_fd *f = &pr->fds[fd];
    if (f->type == R3_FD_DEVNULL || f->type == R3_FD_DEVURAND) return (long long)cnt;
    if (f->type == R3_FD_TTY) {
        u8 tmp[256];
        u64 done = 0;
        while (done < cnt) {
            u64 chunk = cnt - done; if (chunk > sizeof tmp) chunk = sizeof tmp;
            if (r3_copy_from_user(pr, tmp, ubuf + done, chunk) < 0) return -LX_EFAULT;
            for (u64 i = 0; i < chunk; i++) {
                putc((char)tmp[i]);
#if defined(GFX_H) && !defined(RING3_NO_HW)
                r3_gui_tty_putc(pr, (char)tmp[i]);
#endif
            }
            done += chunk;
        }
        return (long long)done;
    }
    if (f->type == R3_FD_RAMFS) {
        int fi = f->ref_idx;
        if (fsn[fi].dir) return -LX_EISDIR;
        u8 *tmp = (u8 *)kmalloc(cnt);
        if (!tmp) return -LX_ENOMEM;
        if (r3_copy_from_user(pr, tmp, ubuf, cnt) < 0) { kfree(tmp); return -LX_EFAULT; }
        int w;
        if (!use_off && f->off == fsn[fi].size) {
            w = fs_write(fi, (const char *)tmp, (int)cnt, 1);
            if (w >= 0) f->off = fsn[fi].size;
        } else {
            u32 pos = use_off ? off_val : f->off;
            u32 need = pos + (u32)cnt;
            if (need > fsn[fi].size) {
                u8 *nb = (u8 *)kmalloc(need);
                if (!nb) { kfree(tmp); return -LX_ENOMEM; }
                for (u32 i = 0; i < fsn[fi].size; i++) nb[i] = fsdata[fi] ? fsdata[fi][i] : 0;
                for (u32 i = fsn[fi].size; i < need; i++) nb[i] = 0;
                for (u32 i = 0; i < (u32)cnt; i++) nb[pos + i] = tmp[i];
                w = fs_write(fi, (const char *)nb, (int)need, 0);
                kfree(nb);
                if (w >= 0) w = (int)cnt;
            } else {
                for (u32 i = 0; i < (u32)cnt; i++) fsdata[fi][pos + i] = tmp[i];
                w = (int)cnt;
            }
            if (!use_off && w >= 0) f->off += (u32)w;
        }
        kfree(tmp);
        return w >= 0 ? (long long)w : -LX_EIO;
    }
    if (f->type == R3_FD_PIPE && f->ref_idx < R3_MAX_PIPES) {
        struct r3_pipe *pp = &pr->pipes[f->ref_idx];
        if (pp->r_refs == 0) return -LX_EPIPE;
        u32 room = R3_PIPE_SZ - pp->count;
        if (room == 0) return -LX_EAGAIN;
        u32 n = room < cnt ? room : (u32)cnt;
        u8 tmp[256];
        u32 done = 0;
        while (done < n) {
            u32 chunk = n - done; if (chunk > sizeof tmp) chunk = sizeof tmp;
            if (r3_copy_from_user(pr, tmp, ubuf + done, chunk) < 0) return -LX_EFAULT;
            for (u32 i = 0; i < chunk; i++) {
                pp->buf[pp->tail] = tmp[i];
                pp->tail = (pp->tail + 1u) % R3_PIPE_SZ;
            }
            pp->count += chunk;
            done += chunk;
        }
        r3_wake_io(pr);
        return (long long)done;
    }
    if (f->type == R3_FD_SOCK && f->ref_idx < R3_MAX_SOCKS) {
#ifdef NET_H
        struct r3_sock *sk = &pr->socks[f->ref_idx];
        if (sk->stype == 1 && sk->connected) {
            u8 tmp[1400];
            u64 done = 0;
            while (done < cnt) {
                u64 chunk = cnt - done; if (chunk > sizeof tmp) chunk = sizeof tmp;
                if (r3_copy_from_user(pr, tmp, ubuf + done, chunk) < 0) return -LX_EFAULT;
                if (tcp_send(tmp, (int)chunk) < 0) return -LX_EIO;
                done += chunk;
            }
            return (long long)done;
        }
#endif
    }
    return -LX_EBADF;
}

/* ---------- Главный диспетчер Linux x86_64 syscalls ---------- */
static void r3_dispatch_frame(struct r3_proc *pr, struct r3_trap_frame *f) {
    u64 num = f->rax, a1 = f->rdi, a2 = f->rsi, a3 = f->rdx, a4 = f->r10, a5 = f->r8, a6 = f->r9;
    struct r3_thread *cur = &pr->threads[pr->cur_thr];
    pr->syscalls_cnt++;
    if ((u32)num == LX_SYS_SHIM) {
        f->rax = (u64)r3_handle_shim(pr, (u32)(num >> 32), a1, a2, a3, a4, a5, a6, f->rsp);
        return;
    }
    long long ret = -LX_ENOSYS;

    switch (num) {
        case LX_SYS_read:
            ret = r3_fd_read(pr, (int)a1, a2, a3, 0, 0);
            break;
        case LX_SYS_write:
            ret = r3_fd_write(pr, (int)a1, a2, a3, 0, 0);
            break;
        case LX_SYS_pread64:
            ret = r3_fd_read(pr, (int)a1, a2, a3, 1, (u32)a4);
            break;
        case LX_SYS_pwrite64:
            ret = r3_fd_write(pr, (int)a1, a2, a3, 1, (u32)a4);
            break;
        case LX_SYS_readv:
        case LX_SYS_writev: {
            long long total = 0;
            for (u64 i = 0; i < a3 && i < 64u; i++) {
                u64 iov[2];
                if (r3_copy_from_user(pr, iov, a2 + i * 16ULL, 16) < 0) { total = -LX_EFAULT; break; }
                if (iov[1] == 0) continue;
                long long r = (num == LX_SYS_readv)
                    ? r3_fd_read(pr, (int)a1, iov[0], iov[1], 0, 0)
                    : r3_fd_write(pr, (int)a1, iov[0], iov[1], 0, 0);
                if (r < 0) { if (total == 0) total = r; break; }
                total += r;
                if ((u64)r < iov[1]) break;
            }
            ret = total;
            break;
        }
        case LX_SYS_open: {
            char p[128];
            if (r3_copy_str_from_user(pr, p, sizeof p, a1) < 0) { ret = -LX_EFAULT; break; }
            ret = r3_open_path(pr, p, (int)a2);
            break;
        }
        case LX_SYS_openat: {
            char p[128], full[256];
            if (r3_copy_str_from_user(pr, p, sizeof p, a2) < 0) { ret = -LX_EFAULT; break; }
            int dfd = (int)a1;
            if (p[0] != '/' && dfd >= 0 && dfd < R3_MAX_FDS && pr->fds[dfd].path[0]) {
                int k = 0;
                for (int i = 0; pr->fds[dfd].path[i] && k < 120; i++) full[k++] = pr->fds[dfd].path[i];
                if (k == 0 || full[k - 1] != '/') full[k++] = '/';
                for (int i = 0; p[i] && k < 254; i++) full[k++] = p[i];
                full[k] = 0;
                ret = r3_open_path(pr, full, (int)a3);
            } else {
                ret = r3_open_path(pr, p, (int)a3);
            }
            break;
        }
        case LX_SYS_close: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            r3_close_fd_slot(pr, fd);
            ret = 0;
            break;
        }
        case LX_SYS_stat:
        case LX_SYS_lstat: {
            char p[128]; u8 st[144];
            if (r3_copy_str_from_user(pr, p, sizeof p, a1) < 0) { ret = -LX_EFAULT; break; }
            int r = r3_stat_path(pr, p, st);
            if (r < 0) { ret = r; break; }
            ret = (r3_copy_to_user(pr, a2, st, 144) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_newfstatat: {
            char p[128]; u8 st[144];
            if (r3_copy_str_from_user(pr, p, sizeof p, a2) < 0) { ret = -LX_EFAULT; break; }
            int r = r3_stat_path(pr, p, st);
            if (r < 0) { ret = r; break; }
            ret = (r3_copy_to_user(pr, a3, st, 144) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_fstat: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            struct r3_fd *fobj = &pr->fds[fd];
            u8 st[144];
            if (fobj->type == R3_FD_TTY || fobj->type == R3_FD_DEVNULL || fobj->type == R3_FD_DEVURAND)
                r3_fill_stat(st, (u64)(fd + 1), 0020000u | 0666u, 0);
            else if (fobj->type == R3_FD_RAMFS)
                r3_fill_stat(st, (u64)(fobj->ref_idx + 1), fsn[fobj->ref_idx].dir ? (0040000u | 0755u) : (0100000u | 0644u), fsn[fobj->ref_idx].size);
            else if (fobj->type == R3_FD_ISO)
                r3_fill_stat(st, 10000ULL + fobj->iso_lba, (fobj->flags & 2u) ? (0040000u | 0555u) : (0100000u | 0444u), fobj->iso_size);
            else if (fobj->type == R3_FD_PIPE) r3_fill_stat(st, 20000ULL + fobj->ref_idx, 0010000u | 0600u, 0);
            else r3_fill_stat(st, 30000ULL + fobj->ref_idx, 0140000u | 0666u, 0);
            ret = (r3_copy_to_user(pr, a2, st, 144) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_access:
        case LX_SYS_faccessat: {
            char p[128]; u8 st[144];
            u64 pu = (num == LX_SYS_access) ? a1 : a2;
            if (r3_copy_str_from_user(pr, p, sizeof p, pu) < 0) { ret = -LX_EFAULT; break; }
            ret = r3_stat_path(pr, p, st);
            break;
        }
        case LX_SYS_lseek: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            struct r3_fd *fobj = &pr->fds[fd];
            long long sz = (fobj->type == R3_FD_RAMFS) ? (long long)fsn[fobj->ref_idx].size
                         : (fobj->type == R3_FD_ISO)   ? (long long)fobj->iso_size : 0;
            long long off = (long long)a2;
            long long np = (a3 == 0) ? off : (a3 == 1) ? ((long long)fobj->off + off) : (a3 == 2) ? (sz + off) : -1;
            if (np < 0) { ret = -LX_EINVAL; break; }
            fobj->off = (u32)np;
            ret = np;
            break;
        }
        case LX_SYS_getdents64: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            struct r3_fd *fobj = &pr->fds[fd];
            if (!(fobj->flags & 2u)) { ret = -LX_ENOTDIR; break; }
            struct r3_dent_acc acc = { pr, a2, (u32)a3, 0, fobj->off, 0 };
            if (fobj->type == R3_FD_RAMFS) {
                int dir = fobj->ref_idx;
                for (int i = 1; i < FS_MAXN; i++) {
                    if (fsn[i].used && fsn[i].parent == (u16)dir) {
                        if (r3_dent_emit(&acc, fsn[i].name, fsn[i].dir ? 4u : 8u, (u64)(i + 1)) <= 0) break;
                    }
                }
            } else if (fobj->type == R3_FD_ISO) {
                iso_list(fobj->path, r3_iso_dent_cb, &acc);
            }
            fobj->off = acc.seen;
            ret = (long long)acc.pos;
            break;
        }
        case LX_SYS_getcwd: {
            int n = r3_slen(pr->cwd) + 1;
            if ((u64)n > a2) { ret = -LX_EINVAL; break; }
            ret = (r3_copy_to_user(pr, a1, pr->cwd, (u64)n) < 0) ? -LX_EFAULT : (long long)n;
            break;
        }
        case LX_SYS_chdir: {
            char p[128], np[128]; u8 st[144];
            if (r3_copy_str_from_user(pr, p, sizeof p, a1) < 0) { ret = -LX_EFAULT; break; }
            r3_norm_path(pr, p, np, sizeof np);
            if (r3_stat_path(pr, np, st) < 0) { ret = -LX_ENOENT; break; }
            if (((*(u32 *)(st + 24)) & 0170000u) != 0040000u) { ret = -LX_ENOTDIR; break; }
            r3_scpy(pr->cwd, sizeof pr->cwd, np);
            ret = 0;
            break;
        }
        case LX_SYS_mkdir:
        case LX_SYS_mkdirat: {
            char p[128], np[128];
            u64 pu = (num == LX_SYS_mkdir) ? a1 : a2;
            if (r3_copy_str_from_user(pr, p, sizeof p, pu) < 0) { ret = -LX_EFAULT; break; }
            r3_norm_path(pr, p, np, sizeof np);
            int r = fs_create(np, 1);
            ret = (r >= 0) ? 0 : (r == FS_EEXIST ? -LX_EEXIST : -LX_EIO);
            break;
        }
        case LX_SYS_rmdir:
        case LX_SYS_unlink:
        case LX_SYS_unlinkat: {
            char p[128], np[128];
            u64 pu = (num == LX_SYS_unlinkat) ? a2 : a1;
            if (r3_copy_str_from_user(pr, p, sizeof p, pu) < 0) { ret = -LX_EFAULT; break; }
            r3_norm_path(pr, p, np, sizeof np);
            int fi = fs_resolve(np);
            if (fi < 0) { ret = -LX_ENOENT; break; }
            ret = (fs_remove(fi) == 0) ? 0 : -LX_EIO;
            break;
        }
        case LX_SYS_rename: {
            char p1[128], p2[128], n1[128], n2[128];
            if (r3_copy_str_from_user(pr, p1, sizeof p1, a1) < 0 ||
                r3_copy_str_from_user(pr, p2, sizeof p2, a2) < 0) { ret = -LX_EFAULT; break; }
            r3_norm_path(pr, p1, n1, sizeof n1); r3_norm_path(pr, p2, n2, sizeof n2);
            ret = (fs_move(n1, n2) == 0) ? 0 : -LX_ENOENT;
            break;
        }
        case LX_SYS_readlink:
        case LX_SYS_readlinkat: {
            char p[128];
            u64 pu = (num == LX_SYS_readlink) ? a1 : a2;
            u64 ub = (num == LX_SYS_readlink) ? a2 : a3;
            u64 sz = (num == LX_SYS_readlink) ? a3 : a4;
            if (r3_copy_str_from_user(pr, p, sizeof p, pu) < 0) { ret = -LX_EFAULT; break; }
            if (r3_streq(p, "/proc/self/exe")) {
                u64 n = (u64)r3_slen(pr->exe_path);
                if (n > sz) n = sz;
                ret = (r3_copy_to_user(pr, ub, pr->exe_path, n) < 0) ? -LX_EFAULT : (long long)n;
            } else ret = -LX_ENOENT;
            break;
        }
        case LX_SYS_dup:
        case LX_SYS_dup2:
        case LX_SYS_dup3: {
            int oldfd = (int)a1;
            if (oldfd < 0 || oldfd >= R3_MAX_FDS || pr->fds[oldfd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            int newfd = (num == LX_SYS_dup) ? r3_alloc_fd(pr, 0) : (int)a2;
            if (newfd < 0 || newfd >= R3_MAX_FDS) { ret = -LX_EMFILE; break; }
            if (newfd != oldfd) {
                if (pr->fds[newfd].type != R3_FD_NONE) r3_close_fd_slot(pr, newfd);
                pr->fds[newfd] = pr->fds[oldfd];
                if (pr->fds[newfd].type == R3_FD_PIPE && pr->fds[newfd].ref_idx < R3_MAX_PIPES) {
                    if (pr->fds[newfd].flags & 4u) pr->pipes[pr->fds[newfd].ref_idx].w_refs++;
                    else pr->pipes[pr->fds[newfd].ref_idx].r_refs++;
                }
            }
            ret = newfd;
            break;
        }
        case LX_SYS_fcntl: {
            int fd = (int)a1, cmd = (int)a2;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            if (cmd == 0) { /* F_DUPFD */
                int nf = r3_alloc_fd(pr, (int)a3);
                if (nf < 0) { ret = -LX_EMFILE; break; }
                pr->fds[nf] = pr->fds[fd];
                ret = nf;
            } else if (cmd == 1 || cmd == 2) ret = 0; /* F_GETFD / F_SETFD */
            else if (cmd == 3) ret = (pr->fds[fd].flags & 1u) ? 0x800 : 0; /* F_GETFL */
            else if (cmd == 4) { if (a3 & 0x800) pr->fds[fd].flags |= 1u; else pr->fds[fd].flags &= ~1u; ret = 0; }
            else if (cmd == 5 && a3) { u16 unlck = 2; r3_copy_to_user(pr, a3, &unlck, 2); ret = 0; } /* F_GETLK -> F_UNLCK */
            else ret = 0;
            break;
        }
        case LX_SYS_ioctl: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            if (a2 == 0x5421u) { /* FIONBIO */
                int v = 0;
                if (r3_copy_from_user(pr, &v, a3, 4) < 0) { ret = -LX_EFAULT; break; }
                if (v) pr->fds[fd].flags |= 1u; else pr->fds[fd].flags &= ~1u;
                ret = 0;
            } else if (a2 == 0x5413u && pr->fds[fd].type == R3_FD_TTY) { /* TIOCGWINSZ */
                u16 ws[4] = { 25, 80, 800, 600 };
                ret = (r3_copy_to_user(pr, a3, ws, 8) < 0) ? -LX_EFAULT : 0;
            } else ret = -LX_ENOTTY;
            break;
        }
        case LX_SYS_pipe:
        case LX_SYS_pipe2: {
            int pi = -1;
            for (int i = 0; i < R3_MAX_PIPES; i++) if (!pr->pipes[i].used) { pi = i; break; }
            if (pi < 0) { ret = -LX_EMFILE; break; }
            int rfd = r3_alloc_fd(pr, 3);
            if (rfd < 0) { ret = -LX_EMFILE; break; }
            pr->fds[rfd].type = R3_FD_PIPE; pr->fds[rfd].ref_idx = (u16)pi; pr->fds[rfd].flags = (num == LX_SYS_pipe2 && (a2 & 0x800)) ? 1u : 0u;
            int wfd = r3_alloc_fd(pr, rfd + 1);
            if (wfd < 0) { pr->fds[rfd].type = R3_FD_NONE; ret = -LX_EMFILE; break; }
            pr->fds[wfd].type = R3_FD_PIPE; pr->fds[wfd].ref_idx = (u16)pi; pr->fds[wfd].flags = (u8)(4u | (pr->fds[rfd].flags & 1u));
            pr->pipes[pi].used = 1; pr->pipes[pi].r_refs = 1; pr->pipes[pi].w_refs = 1;
            pr->pipes[pi].head = pr->pipes[pi].tail = pr->pipes[pi].count = 0;
            int pair[2] = { rfd, wfd };
            if (r3_copy_to_user(pr, a1, pair, 8) < 0) { r3_close_fd_slot(pr, rfd); r3_close_fd_slot(pr, wfd); ret = -LX_EFAULT; break; }
            ret = 0;
            break;
        }
        /* ---------- Память: brk / mmap / munmap / mprotect ---------- */
        case LX_SYS_brk: {
            if (a1 == 0) { ret = (long long)pr->brk_cur; break; }
            if (a1 >= pr->brk_base && a1 <= pr->brk_base + R3_BRK_MAX_OFF) {
                for (u64 pg = (pr->brk_cur + 4095ULL) & ~4095ULL; pg < a1; pg += 4096ULL) {
                    if (!r3_vmm_map_page(pr, pg)) { ret = (long long)pr->brk_cur; goto out_set; }
                }
                pr->brk_cur = a1;
            }
            ret = (long long)pr->brk_cur;
            break;
        }
        case LX_SYS_mmap: {
            /* mmap(addr=a1, length=a2, prot=a3, flags=a4, fd=a5, offset=a6) */
            if (a2 == 0) { ret = -LX_EINVAL; break; }
            u64 len_pg = (a2 + 4095ULL) & ~4095ULL;
            u64 va;
            if ((a4 & 0x10u) && a1 >= R3_USER_BASE && a1 + len_pg <= R3_USER_LIMIT) { /* MAP_FIXED */
                va = a1 & ~4095ULL;
            } else {
                va = pr->mmap_next;
                if (va + len_pg > R3_MMAP_LIMIT) { ret = -LX_ENOMEM; break; }
                pr->mmap_next = va + len_pg + 4096ULL; /* 1 guard page between mappings */
            }
            for (u64 off = 0; off < len_pg; off += 4096ULL) {
                if (!r3_vmm_map_page(pr, va + off)) {
                    for (u64 u = 0; u < off; u += 4096ULL) r3_vmm_unmap_page(pr, va + u);
                    ret = -LX_ENOMEM;
                    goto out_set;
                }
            }
            if (!(a4 & 0x20u) && (int)a5 >= 0) { /* файловый mmap (не MAP_ANONYMOUS) */
                (void)r3_fd_read(pr, (int)a5, va, a2, 1, (u32)a6);
            }
            ret = (long long)va;
            break;
        }
        case LX_SYS_munmap: {
            if (a2 == 0 || !r3_va_ok(a1, a2)) { ret = -LX_EINVAL; break; }
            u64 va = a1 & ~4095ULL, len_pg = (a2 + 4095ULL) & ~4095ULL;
            for (u64 off = 0; off < len_pg; off += 4096ULL) r3_vmm_unmap_page(pr, va + off);
            ret = 0;
            break;
        }
        case LX_SYS_mprotect:
            ret = 0;
            break;
        case LX_SYS_mremap: {
            /* Простая реализация mremap через новое отображение + копирование */
            if (a3 == 0 || !r3_va_ok(a1, a2)) { ret = -LX_EINVAL; break; }
            u64 len_pg = (a3 + 4095ULL) & ~4095ULL;
            u64 va = pr->mmap_next;
            if (va + len_pg > R3_MMAP_LIMIT) { ret = -LX_ENOMEM; break; }
            pr->mmap_next = va + len_pg + 4096ULL;
            for (u64 off = 0; off < len_pg; off += 4096ULL) {
                if (!r3_vmm_map_page(pr, va + off)) { ret = -LX_ENOMEM; goto out_set; }
            }
            u64 cp = a2 < a3 ? a2 : a3;
            u8 tmp[512];
            for (u64 d = 0; d < cp; ) {
                u64 ch = cp - d; if (ch > sizeof tmp) ch = sizeof tmp;
                if (r3_copy_from_user(pr, tmp, a1 + d, ch) == 0) r3_copy_to_user(pr, va + d, tmp, ch);
                d += ch;
            }
            for (u64 off = 0; off < ((a2 + 4095ULL) & ~4095ULL); off += 4096ULL) r3_vmm_unmap_page(pr, (a1 & ~4095ULL) + off);
            ret = (long long)va;
            break;
        }
        /* ---------- Сокеты (UDP + TCP + Loopback 127.0.0.1) ---------- */
        case LX_SYS_socket: {
            int dom = (int)a1, stype = (int)(a2 & 0xFF);
            if (dom != 2) { ret = -LX_EAFNOSUPPORT; break; } /* AF_INET */
            if (stype != 1 && stype != 2) { ret = -LX_EINVAL; break; }
            int si = -1;
            for (int i = 0; i < R3_MAX_SOCKS; i++) if (!pr->socks[i].used) { si = i; break; }
            if (si < 0) { ret = -LX_EMFILE; break; }
            int fd = r3_alloc_fd(pr, 3);
            if (fd < 0) { ret = -LX_EMFILE; break; }
            struct r3_sock *sk = &pr->socks[si];
            for (unsigned k = 0; k < sizeof(*sk); k++) ((u8 *)sk)[k] = 0;
            sk->used = 1; sk->stype = stype;
            pr->fds[fd].type = R3_FD_SOCK;
            pr->fds[fd].ref_idx = (u16)si;
            pr->fds[fd].flags = (a2 & 0x800) ? 1u : 0u; /* SOCK_NONBLOCK */
            ret = fd;
            break;
        }
        case LX_SYS_bind: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type != R3_FD_SOCK) { ret = -LX_ENOTSOCK; break; }
            u8 sa[16];
            if (a3 < 16 || r3_copy_from_user(pr, sa, a2, 16) < 0) { ret = -LX_EFAULT; break; }
            u16 port = (u16)((sa[2] << 8) | sa[3]);
            u32 ip = ((u32)sa[4] << 24) | ((u32)sa[5] << 16) | ((u32)sa[6] << 8) | sa[7];
            if (port == 0) port = (u16)(pr->next_ephem_port++);
            struct r3_sock *sk = &pr->socks[pr->fds[fd].ref_idx];
            sk->local_ip = ip; sk->local_port = port; sk->bound = 1;
            ret = 0;
            break;
        }
        case LX_SYS_connect: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type != R3_FD_SOCK) { ret = -LX_ENOTSOCK; break; }
            u8 sa[16];
            if (a3 < 16 || r3_copy_from_user(pr, sa, a2, 16) < 0) { ret = -LX_EFAULT; break; }
            u16 port = (u16)((sa[2] << 8) | sa[3]);
            u32 ip = ((u32)sa[4] << 24) | ((u32)sa[5] << 16) | ((u32)sa[6] << 8) | sa[7];
            struct r3_sock *sk = &pr->socks[pr->fds[fd].ref_idx];
            sk->peer_ip = ip; sk->peer_port = port;
            if (sk->stype == 2) {
                if (!sk->bound) { sk->local_port = (u16)(pr->next_ephem_port++); sk->bound = 1; }
                sk->connected = 1;
                ret = 0;
            } else {
#ifdef NET_H
                static u8 r3_tcp_rxbuf[8192] XBSS;
                tcp_buf = r3_tcp_rxbuf; tcp_bmax = sizeof r3_tcp_rxbuf;
                if (tcp_connect(ip, port) == 0) { sk->connected = 1; ret = 0; }
                else ret = -LX_ECONNREFUSED;
#else
                ret = -LX_ECONNREFUSED;
#endif
            }
            break;
        }
        case LX_SYS_sendto: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type != R3_FD_SOCK) { ret = -LX_ENOTSOCK; break; }
            struct r3_sock *sk = &pr->socks[pr->fds[fd].ref_idx];
            if (sk->stype == 1) { ret = r3_fd_write(pr, fd, a2, a3, 0, 0); break; }
            u32 dst_ip = sk->peer_ip; u16 dst_port = sk->peer_port;
            if (a5 && a6 >= 16) {
                u8 sa[16];
                if (r3_copy_from_user(pr, sa, a5, 16) < 0) { ret = -LX_EFAULT; break; }
                dst_port = (u16)((sa[2] << 8) | sa[3]);
                dst_ip = ((u32)sa[4] << 24) | ((u32)sa[5] << 16) | ((u32)sa[6] << 8) | sa[7];
            }
            if (!dst_port) { ret = -LX_EINVAL; break; }
            if (!sk->bound) { sk->local_port = (u16)(pr->next_ephem_port++); sk->bound = 1; }
            u32 plen = (a3 > R3_UDP_PKTMAX) ? R3_UDP_PKTMAX : (u32)a3;
            u8 pkt[R3_UDP_PKTMAX];
            if (plen > 0 && r3_copy_from_user(pr, pkt, a2, plen) < 0) { ret = -LX_EFAULT; break; }
            /* Loopback 127.x.x.x или свой IP -> мгновенная доставка локальному сокету! */
            if ((dst_ip >> 24) == 127u
#ifdef NET_H
                || (nip && dst_ip == nip)
#endif
            ) {
                r3_udp_deliver_to_proc(pr, 0x7F000001u, sk->local_port, dst_port, pkt, (int)plen);
                ret = (long long)plen;
            } else {
#ifdef NET_H
                const u8 *mac = (dst_ip == 0xFFFFFFFFu) ? bcast : net_mac_for(dst_ip);
                if (!mac) { ret = -LX_EIO; break; }
                ret = (udp_send(mac, nip, dst_ip, sk->local_port, dst_port, pkt, (int)plen) >= 0) ? (long long)plen : -LX_EIO;
#else
                ret = -LX_EIO;
#endif
            }
            break;
        }
        case LX_SYS_recvfrom: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type != R3_FD_SOCK) { ret = -LX_ENOTSOCK; break; }
            struct r3_sock *sk = &pr->socks[pr->fds[fd].ref_idx];
            int nonblock = (pr->fds[fd].flags & 1u) || ((a4 & 0x40u) != 0); /* O_NONBLOCK | MSG_DONTWAIT */
#ifdef NET_H
            net_poll();
#endif
            if (sk->stype == 2) {
                if (sk->rx_cnt == 0) {
                    if (nonblock) { ret = -LX_EAGAIN; break; }
#ifndef RING3_NO_HW
                    /* Блокирующий recvfrom: отдаём квант другим потокам и перезапускаем syscall при поступлении пакета */
                    cur->state = THR_WAIT_IO;
                    cur->sleep_until = r3_now_ms_hw() + 50ULL;
                    f->rip -= 2ULL;
                    r3_switch_thread(pr, f, 1);
                    return;
#else
                    ret = -LX_EAGAIN; break;
#endif
                }
                struct r3_udp_pkt *p = &sk->rxq[sk->rx_head];
                u32 n = p->len < a3 ? p->len : (u32)a3;
                if (n > 0 && r3_copy_to_user(pr, a2, p->data, n) < 0) { ret = -LX_EFAULT; break; }
                if (a5 && a6) {
                    u8 sa[16]; for (int i = 0; i < 16; i++) sa[i] = 0;
                    sa[0] = 2; sa[1] = 0; /* AF_INET */
                    sa[2] = (u8)(p->src_port >> 8); sa[3] = (u8)(p->src_port & 0xFF);
                    sa[4] = (u8)(p->src_ip >> 24); sa[5] = (u8)(p->src_ip >> 16);
                    sa[6] = (u8)(p->src_ip >> 8);  sa[7] = (u8)(p->src_ip & 0xFF);
                    u32 slen = 16;
                    r3_copy_to_user(pr, a5, sa, 16);
                    r3_copy_to_user(pr, a6, &slen, 4);
                }
                sk->rx_head = (sk->rx_head + 1u) % R3_UDP_QCAP;
                sk->rx_cnt--;
                ret = (long long)n;
            } else {
                ret = r3_fd_read(pr, fd, a2, a3, 0, 0);
            }
            break;
        }
        case LX_SYS_getsockname:
        case LX_SYS_getpeername: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type != R3_FD_SOCK) { ret = -LX_ENOTSOCK; break; }
            struct r3_sock *sk = &pr->socks[pr->fds[fd].ref_idx];
            u32 ip = (num == LX_SYS_getsockname) ? sk->local_ip : sk->peer_ip;
            u16 pt = (num == LX_SYS_getsockname) ? sk->local_port : sk->peer_port;
            u8 sa[16]; for (int i = 0; i < 16; i++) sa[i] = 0;
            sa[0] = 2; sa[2] = (u8)(pt >> 8); sa[3] = (u8)(pt & 0xFF);
            sa[4] = (u8)(ip >> 24); sa[5] = (u8)(ip >> 16); sa[6] = (u8)(ip >> 8); sa[7] = (u8)(ip & 0xFF);
            u32 slen = 16;
            if (r3_copy_to_user(pr, a2, sa, 16) < 0 || r3_copy_to_user(pr, a3, &slen, 4) < 0) { ret = -LX_EFAULT; break; }
            ret = 0;
            break;
        }
        case LX_SYS_setsockopt:
        case LX_SYS_getsockopt:
        case LX_SYS_shutdown:
        case LX_SYS_listen:
        case LX_SYS_flock:
        case LX_SYS_fsync:
        case LX_SYS_fdatasync:
        case LX_SYS_chmod:
        case LX_SYS_fchmod:
        case LX_SYS_chown:
        case LX_SYS_fchown:
        case LX_SYS_lchown:
        case LX_SYS_prctl:
        case LX_SYS_utimensat:
        case LX_SYS_fallocate:
        case LX_SYS_fadvise64:
        case LX_SYS_setpgid:
        case LX_SYS_setsid:
            ret = 0;
            break;
        case LX_SYS_ftruncate: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type == R3_FD_NONE) { ret = -LX_EBADF; break; }
            if (pr->fds[fd].type == R3_FD_RAMFS) {
                int fi = pr->fds[fd].ref_idx;
                u32 nsz = (u32)a2;
                if (!fsn[fi].dir) {
                    if (nsz == 0) fs_write(fi, "", 0, 0);
                    else if (nsz < fsn[fi].size) fsn[fi].size = nsz;
                    else if (nsz > fsn[fi].size) {
                        u8 *nb = (u8 *)kcalloc(1, nsz);
                        if (!nb) { ret = -LX_ENOMEM; break; }
                        for (u32 i = 0; i < fsn[fi].size; i++) nb[i] = fsdata[fi] ? fsdata[fi][i] : 0;
                        fs_write(fi, (const char *)nb, (int)nsz, 0);
                        kfree(nb);
                    }
                }
            }
            ret = 0;
            break;
        }
        case LX_SYS_accept:
        case LX_SYS_accept4:
            ret = -LX_EAGAIN;
            break;
        case LX_SYS_socketpair: {
            /* Реализуем socketpair(AF_UNIX, ...) через пару pipe для wake-up / self-pipe паттернов */
            int pi = -1;
            for (int i = 0; i < R3_MAX_PIPES; i++) if (!pr->pipes[i].used) { pi = i; break; }
            if (pi < 0) { ret = -LX_EMFILE; break; }
            int rfd = r3_alloc_fd(pr, 3);
            if (rfd < 0) { ret = -LX_EMFILE; break; }
            pr->fds[rfd].type = R3_FD_PIPE; pr->fds[rfd].ref_idx = (u16)pi; pr->fds[rfd].flags = (a2 & 0x800) ? 1u : 0u;
            int wfd = r3_alloc_fd(pr, rfd + 1);
            if (wfd < 0) { pr->fds[rfd].type = R3_FD_NONE; ret = -LX_EMFILE; break; }
            pr->fds[wfd].type = R3_FD_PIPE; pr->fds[wfd].ref_idx = (u16)pi; pr->fds[wfd].flags = (u8)(4u | (pr->fds[rfd].flags & 1u));
            pr->pipes[pi].used = 1; pr->pipes[pi].r_refs = 1; pr->pipes[pi].w_refs = 1;
            pr->pipes[pi].head = pr->pipes[pi].tail = pr->pipes[pi].count = 0;
            int pair[2] = { rfd, wfd };
            if (r3_copy_to_user(pr, a4, pair, 8) < 0) { r3_close_fd_slot(pr, rfd); r3_close_fd_slot(pr, wfd); ret = -LX_EFAULT; break; }
            ret = 0;
            break;
        }
        case LX_SYS_sendmsg:
        case LX_SYS_recvmsg: {
            int fd = (int)a1;
            if (fd < 0 || fd >= R3_MAX_FDS || pr->fds[fd].type != R3_FD_SOCK) { ret = -LX_ENOTSOCK; break; }
            /* Linux x86_64 struct msghdr: msg_name(0), msg_namelen(8), pad(12), msg_iov(16), msg_iovlen(24), msg_control(32), msg_controllen(40), msg_flags(48) */
            u64 mh[7];
            if (r3_copy_from_user(pr, mh, a2, 56) < 0) { ret = -LX_EFAULT; break; }
            u64 iov[2] = { 0, 0 };
            if (mh[3] > 0 && mh[2]) {
                if (r3_copy_from_user(pr, iov, mh[2], 16) < 0) { ret = -LX_EFAULT; break; }
            }
            struct r3_trap_frame sub = *f;
            if (num == LX_SYS_sendmsg) {
                sub.rax = LX_SYS_sendto; sub.rdi = a1; sub.rsi = iov[0]; sub.rdx = iov[1];
                sub.r10 = a3; sub.r8 = mh[0]; sub.r9 = (u32)mh[1];
                r3_dispatch_frame(pr, &sub);
                ret = (long long)sub.rax;
            } else {
                u32 nl = (u32)mh[1];
                u64 nl_va = mh[0] ? (a2 + 8ULL) : 0ULL;
                (void)nl;
                sub.rax = LX_SYS_recvfrom; sub.rdi = a1; sub.rsi = iov[0]; sub.rdx = iov[1];
                sub.r10 = a3 | 0x40ULL; /* MSG_DONTWAIT чтобы не зацикливать sub-frame */
                sub.r8 = mh[0]; sub.r9 = nl_va;
                r3_dispatch_frame(pr, &sub);
                if (mh[5]) { u64 z = 0; r3_copy_to_user(pr, a2 + 40ULL, &z, 8); } /* msg_controllen=0 */
                ret = (long long)sub.rax;
            }
            break;
        }
        case LX_SYS_kill:
        case LX_SYS_tkill:
        case LX_SYS_tgkill: {
            int sig = (num == LX_SYS_tgkill) ? (int)a3 : (int)a2;
            if (sig == 6 || sig == 9 || sig == 15) { /* SIGABRT/SIGKILL/SIGTERM */
                guard_is_exit = 1; guard_exit_code = 128 + sig; guard_active = 0;
#ifndef RING3_NO_HW
                guard_restore();
#endif
            }
            ret = 0;
            break;
        }
        case LX_SYS_poll:
        case LX_SYS_ppoll: {
            u64 nfds = a2;
            if (nfds > 32u) { ret = -LX_EINVAL; break; }
            int timeout_ms = 0;
            if (num == LX_SYS_poll) timeout_ms = (int)a3;
            else if (a3) {
                long long ts[2];
                if (r3_copy_from_user(pr, ts, a3, 16) < 0) { ret = -LX_EFAULT; break; }
                timeout_ms = (int)(ts[0] * 1000LL + ts[1] / 1000000LL);
            } else timeout_ms = -1;
#ifdef NET_H
            net_poll();
#endif
            int ready = 0;
            for (u64 i = 0; i < nfds; i++) {
                struct { int fd; short ev; short rev; } pfd;
                if (r3_copy_from_user(pr, &pfd, a1 + i * 8ULL, 8) < 0) { ret = -LX_EFAULT; goto out_set; }
                pfd.rev = r3_fd_poll_revents(pr, pfd.fd, pfd.ev);
                if (pfd.rev) ready++;
                if (r3_copy_to_user(pr, a1 + i * 8ULL, &pfd, 8) < 0) { ret = -LX_EFAULT; goto out_set; }
            }
            if (ready > 0 || timeout_ms == 0) {
                cur->wait_deadline = 0;
                ret = ready;
                break;
            }
#ifndef RING3_NO_HW
            u64 now = r3_now_ms_hw();
            if (cur->wait_deadline == 0) cur->wait_deadline = (timeout_ms < 0) ? ~0ULL : (now + (u64)timeout_ms);
            if (now >= cur->wait_deadline) { cur->wait_deadline = 0; ret = 0; break; }
            cur->state = THR_WAIT_IO;
            cur->sleep_until = (cur->wait_deadline < now + 10ULL) ? cur->wait_deadline : (now + 10ULL);
            f->rip -= 2ULL;
            r3_switch_thread(pr, f, 1);
            return;
#else
            ret = 0;
            break;
#endif
        }
        case LX_SYS_select: {
            /* Базовый select для таймаута и проверки сокетов */
            int nfds = (int)a1;
            if (nfds < 0 || nfds > 64) { ret = -LX_EINVAL; break; }
            u64 rfds = 0, out_r = 0;
            if (a2 && r3_copy_from_user(pr, &rfds, a2, 8) < 0) { ret = -LX_EFAULT; break; }
#ifdef NET_H
            net_poll();
#endif
            int ready = 0;
            for (int fd = 0; fd < nfds; fd++) {
                if ((rfds & (1ULL << fd)) && (r3_fd_poll_revents(pr, fd, 1) & 1)) { out_r |= (1ULL << fd); ready++; }
            }
            if (a2) r3_copy_to_user(pr, a2, &out_r, 8);
            ret = ready;
            break;
        }
        /* ---------- Потоки, TLS, синхронизация (clone / futex / arch_prctl / nanosleep) ---------- */
        case LX_SYS_clone: {
            /* clone(flags=a1, stack=a2, parent_tid=a3, child_tid=a4, tls=a5) */
            int slot = -1;
            for (int i = 0; i < R3_MAX_THREADS; i++) {
                if (pr->threads[i].state == THR_UNUSED || pr->threads[i].state == THR_ZOMBIE) { slot = i; break; }
            }
            if (slot < 0) { ret = -LX_EAGAIN; break; }
            u32 ctid = pr->next_tid++;
            struct r3_thread *ch = &pr->threads[slot];
            for (unsigned k = 0; k < sizeof(*ch); k++) ((u8 *)ch)[k] = 0;
            ch->state = THR_RUNNABLE;
            ch->tid = ctid;
            ch->ctx = *f;
            ch->ctx.rax = 0;                      /* дочерний поток получает 0 */
            if (a2) ch->ctx.rsp = a2;             /* новый пользовательский стек */
            ch->ctx.rflags |= 0x202ULL;           /* IF=1 */
            ch->ctx.cs = 0x23ULL;
            ch->ctx.ss = 0x1BULL;
            ch->fs_base = (a1 & 0x80000ULL) ? a5 : cur->fs_base; /* CLONE_SETTLS */
#ifndef RING3_NO_HW
            r3_fxsave(ch->fxstate);
#endif
            if ((a1 & 0x100000ULL) && a3) r3_copy_to_user(pr, a3, &ctid, 4); /* CLONE_PARENT_SETTID */
            if ((a1 & 0x1000000ULL) && a4) r3_copy_to_user(pr, a4, &ctid, 4); /* CLONE_CHILD_SETTID */
            if ((a1 & 0x200000ULL) && a4) ch->clear_child_tid = a4;           /* CLONE_CHILD_CLEARTID */
            pr->n_threads++;
            ret = (long long)ctid;
            break;
        }
        case LX_SYS_futex: {
            /* futex(uaddr=a1, op=a2, val=a3, timeout=a4) */
            int op = (int)(a2 & 0x7F);
            if (op == 0 || op == 9) { /* FUTEX_WAIT / FUTEX_WAIT_BITSET */
                u32 v = 0;
                if (r3_copy_from_user(pr, &v, a1, 4) < 0) { ret = -LX_EFAULT; break; }
                if (v != (u32)a3) { ret = -LX_EAGAIN; break; }
                u64 dl = 0;
                if (a4) {
                    long long ts[2];
                    if (r3_copy_from_user(pr, ts, a4, 16) < 0) { ret = -LX_EFAULT; break; }
                    u64 ms = (u64)(ts[0] * 1000LL + (ts[1] + 999999LL) / 1000000LL);
                    dl = r3_now_ms_hw() + (ms ? ms : 1ULL);
                }
#ifndef RING3_NO_HW
                cur->state = THR_FUTEX_WAIT;
                cur->futex_addr = a1;
                cur->sleep_until = dl;
                f->rax = 0;
                r3_switch_thread(pr, f, 1);
                return;
#else
                ret = 0; break;
#endif
            } else if (op == 1 || op == 10) { /* FUTEX_WAKE / FUTEX_WAKE_BITSET */
                int max_w = (int)a3, woken = 0;
                for (int i = 0; i < R3_MAX_THREADS && woken < max_w; i++) {
                    if (pr->threads[i].state == THR_FUTEX_WAIT && pr->threads[i].futex_addr == a1) {
                        pr->threads[i].state = THR_RUNNABLE;
                        pr->threads[i].futex_addr = 0;
                        pr->threads[i].ctx.rax = 0;
                        woken++;
                    }
                }
                ret = woken;
            } else ret = 0;
            break;
        }
        case LX_SYS_arch_prctl: {
            if (a1 == 0x1002u) { /* ARCH_SET_FS */
                cur->fs_base = a2;
#ifndef RING3_NO_HW
                r3_wrmsr(0xC0000100u, a2);
#endif
                ret = 0;
            } else if (a1 == 0x1003u) { /* ARCH_GET_FS */
                ret = (r3_copy_to_user(pr, a2, &cur->fs_base, 8) < 0) ? -LX_EFAULT : 0;
            } else if (a1 == 0x2001u) { /* CravgOS extension: query main PT_TLS {src_va, filesz, memsz, fs_base} */
                u64 info[4] = { pr->tls_src_va, pr->tls_filesz, pr->tls_memsz, pr->tls_fs_base };
                ret = (r3_copy_to_user(pr, a2, info, 32) < 0) ? -LX_EFAULT : 0;
            } else ret = -LX_EINVAL;
            break;
        }
        case LX_SYS_set_tid_address:
            cur->clear_child_tid = a1;
            ret = (long long)cur->tid;
            break;
        case LX_SYS_gettid: ret = (long long)cur->tid; break;
        case LX_SYS_getpid: ret = (long long)pr->pid; break;
        case LX_SYS_getppid: ret = 1; break;
        case LX_SYS_getuid: case LX_SYS_geteuid: case LX_SYS_getgid: case LX_SYS_getegid: ret = 0; break;
        case LX_SYS_sched_yield: {
            f->rax = 0;
#ifndef RING3_NO_HW
            r3_switch_thread(pr, f, 1);
#endif
            return;
        }
        case LX_SYS_sched_getaff: {
            u64 mask = 1ULL;
            if (a2 >= 8 && r3_copy_to_user(pr, a3, &mask, 8) == 0) ret = 8;
            else ret = -LX_EFAULT;
            break;
        }
        case LX_SYS_nanosleep:
        case LX_SYS_clock_nanosleep: {
            u64 ts_va = (num == LX_SYS_nanosleep) ? a1 : a3;
            long long ts[2];
            if (r3_copy_from_user(pr, ts, ts_va, 16) < 0) { ret = -LX_EFAULT; break; }
            u64 ms = (u64)(ts[0] * 1000LL + (ts[1] + 999999LL) / 1000000LL);
            if (ms == 0) { ret = 0; break; }
#ifndef RING3_NO_HW
            cur->state = THR_SLEEPING;
            cur->sleep_until = r3_now_ms_hw() + ms;
            f->rax = 0;
            r3_switch_thread(pr, f, 1);
            return;
#else
            ret = 0; break;
#endif
        }
        case LX_SYS_uname: {
            char u[390];
            for (int i = 0; i < 390; i++) u[i] = 0;
            const char *fields[5] = {"Linux", "cravgos", "6.1.0-cravgos", "CravgOS " CRAVGOS_VERSION " SMP", "x86_64"};
            for (int k = 0; k < 5; k++) {
                const char *s = fields[k];
                for (int i = 0; s[i] && i < 64; i++) u[k * 65 + i] = s[i];
            }
            ret = (r3_copy_to_user(pr, a1, u, 390) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_clock_gettime: {
            u64 us = r3_now_us_hw();
            u64 ts[2] = { us / 1000000ULL, (us % 1000000ULL) * 1000ULL };
            ret = (r3_copy_to_user(pr, a2, ts, 16) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_clock_getres: {
            u64 ts[2] = { 0, 1000ULL };
            ret = (a2 && r3_copy_to_user(pr, a2, ts, 16) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_gettimeofday: {
            u64 us = r3_now_us_hw();
            u64 tv[2] = { 1798400000ULL + us / 1000000ULL, us % 1000000ULL };
            ret = (a1 && r3_copy_to_user(pr, a1, tv, 16) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_getrandom: {
            u8 tmp[256];
            u64 done = 0;
            static u32 r3_prng = 0x5A17C0DEu;
            while (done < a2) {
                u64 ch = a2 - done; if (ch > sizeof tmp) ch = sizeof tmp;
                for (u64 i = 0; i < ch; i++) {
                    r3_prng ^= r3_prng << 13; r3_prng ^= r3_prng >> 17; r3_prng ^= r3_prng << 5;
#ifndef RING3_NO_HW
                    r3_prng ^= rdtsc32();
#endif
                    tmp[i] = (u8)(r3_prng & 0xFFu);
                }
                if (r3_copy_to_user(pr, a1 + done, tmp, ch) < 0) { ret = -LX_EFAULT; goto out_set; }
                done += ch;
            }
            ret = (long long)a2;
            break;
        }
        case LX_SYS_rt_sigaction:
        case LX_SYS_rt_sigprocmask:
        case LX_SYS_sigaltstack:
        case LX_SYS_umask:
            ret = 0;
            break;
        case LX_SYS_getrlimit:
        case LX_SYS_prlimit64: {
            u64 lim[2] = { 64ULL, 64ULL };
            u64 dst = (num == LX_SYS_getrlimit) ? a2 : a4;
            u64 res = (num == LX_SYS_getrlimit) ? a1 : a2;
            if (res == 3) { lim[0] = 8ULL * 1024ULL * 1024ULL; lim[1] = lim[0]; } /* RLIMIT_STACK */
            if (dst && r3_copy_to_user(pr, dst, lim, 16) < 0) { ret = -LX_EFAULT; break; }
            ret = 0;
            break;
        }
        case LX_SYS_sysinfo: {
            u8 si[112]; for (int i = 0; i < 112; i++) si[i] = 0;
            *(u64 *)(si + 0) = r3_now_ms_hw() / 1000ULL;
            *(u64 *)(si + 32) = 256ULL * 1024ULL * 1024ULL; /* totalram */
            *(u64 *)(si + 40) = 192ULL * 1024ULL * 1024ULL; /* freeram */
            *(u16 *)(si + 80) = (u16)pr->n_threads;
            *(u32 *)(si + 104) = 1u;
            ret = (r3_copy_to_user(pr, a1, si, 112) < 0) ? -LX_EFAULT : 0;
            break;
        }
        case LX_SYS_exit: {
            /* Завершаем ТОЛЬКО текущий поток (если есть clear_child_tid -> обнуляем и будим futex!) */
            if (cur->clear_child_tid) {
                u32 z = 0;
                r3_copy_to_user(pr, cur->clear_child_tid, &z, 4);
                for (int i = 0; i < R3_MAX_THREADS; i++) {
                    if (pr->threads[i].state == THR_FUTEX_WAIT && pr->threads[i].futex_addr == cur->clear_child_tid) {
                        pr->threads[i].state = THR_RUNNABLE;
                        pr->threads[i].futex_addr = 0;
                        pr->threads[i].ctx.rax = 0;
                    }
                }
            }
            cur->state = THR_ZOMBIE;
            if (pr->n_threads > 0) pr->n_threads--;
            if (r3_any_alive_thread(pr)) {
#ifndef RING3_NO_HW
                r3_switch_thread(pr, f, 0);
                return;
#else
                ret = 0; break;
#endif
            }
            /* Последний поток -> выход из процесса */
            guard_is_exit = 1;
            guard_exit_code = (int)a1;
            guard_active = 0;
#ifndef RING3_NO_HW
            guard_restore();
#endif
            ret = 0;
            break;
        }
        case LX_SYS_exit_group: {
            guard_is_exit = 1;
            guard_exit_code = (int)a1;
            guard_active = 0;
#ifndef RING3_NO_HW
            guard_restore();
#endif
            ret = 0;
            break;
        }
        default:
            ret = -LX_ENOSYS;
            break;
    }
out_set:
    f->rax = (u64)ret;
}

/* Совместимость с юнит-тестами (test_v016 / test_v017) */
static u64 r3_syscall_core(struct r3_proc *pr, struct syscall_frame *sf) __attribute__((unused));
static u64 r3_syscall_core(struct r3_proc *pr, struct syscall_frame *sf) {
    struct r3_trap_frame tf;
    for (unsigned i = 0; i < sizeof tf; i++) ((u8 *)&tf)[i] = 0;
    tf.rax = sf->rax; tf.rdi = sf->rdi; tf.rsi = sf->rsi; tf.rdx = sf->rdx;
    tf.r10 = sf->r10; tf.r8  = sf->r8;  tf.r9  = sf->r9;
    tf.rip = sf->rip; tf.rflags = sf->rflags;
    r3_dispatch_frame(pr, &tf);
    sf->rax = tf.rax;
    return tf.rax;
}

/* Инициализация Variant II x86_64 TLS + glibc TCB (%fs:0 self-ptr, %fs:0x28 stack canary) для главного потока */
static u64 r3_setup_main_tls(struct r3_proc *pr, const u8 *tls_img, u64 tls_vaddr, u64 tls_filesz, u64 tls_memsz, u64 load_bias) {
    u64 tls_sz = (tls_memsz + 15ULL) & ~15ULL;
    if (tls_sz < 64ULL) tls_sz = 64ULL;
    u64 pre_pages = (tls_sz + 4095ULL) & ~4095ULL;
    u64 fs_base = R3_TLS_BASE + pre_pages;
    /* Маппим страницы ниже fs_base (для TLS-переменных) + 2 страницы начиная с fs_base (TCB + DTV) */
    for (u64 va = R3_TLS_BASE; va < fs_base + 8192ULL; va += 4096ULL) {
        if (!r3_vmm_map_page(pr, va)) return 0;
    }
    if (tls_img && tls_filesz > 0 && tls_filesz <= tls_sz) {
        if (r3_copy_to_user(pr, fs_base - tls_sz, tls_img, tls_filesz) < 0) return 0;
    }
    /* Заполняем glibc TCB по адресу fs_base */
    u64 dtv_va = fs_base + 0x100ULL;
    u64 tcb[8];
    for (int i = 0; i < 8; i++) tcb[i] = 0;
    tcb[0] = fs_base;                         /* %fs:0x00 = self pointer */
    tcb[1] = dtv_va;                          /* %fs:0x08 = dtv */
    tcb[2] = fs_base;                         /* %fs:0x10 = self */
    tcb[3] = 1ULL;                            /* %fs:0x18 = multiple_threads */
    tcb[5] = 0x5A17C0DE1234AB00ULL;           /* %fs:0x28 = __stack_chk_guard (low byte 0) */
    tcb[6] = 0xC0FFEE1928374655ULL;           /* %fs:0x30 = pointer_guard */
    r3_copy_to_user(pr, fs_base, tcb, sizeof tcb);
    /* Минимальный DTV: [0]=gen=1, [1]=module1_tls_start, [2]=0 */
    u64 dtv[4] = { 1ULL, fs_base - tls_sz, 0ULL, 0ULL };
    r3_copy_to_user(pr, dtv_va, dtv, sizeof dtv);
    pr->tls_src_va  = tls_vaddr ? (load_bias + tls_vaddr) : 0ULL;
    pr->tls_filesz  = tls_filesz;
    pr->tls_memsz   = tls_memsz;
    pr->tls_fs_base = fs_base;
    pr->threads[0].fs_base = fs_base;
    return fs_base;
}

#ifndef RING3_NO_HW
void r3_on_syscall(struct r3_trap_frame *f) __attribute__((used));
void r3_on_syscall(struct r3_trap_frame *f) {
    r3_dispatch_frame(&r3_cur, f);
}

void r3_on_timer_irq(struct r3_trap_frame *f) __attribute__((used));
void r3_on_timer_irq(struct r3_trap_frame *f) {
    outb(0x20, 0x20); /* EOI для Master PIC */
    u64 now = r3_now_ms_hw();
#ifdef NET_H
    net_poll();
#endif
    r3_wake_timers(&r3_cur, now);
    if (!r3_cur.sdl || !r3_cur.sdl->inited) {
        for (int k = 0; k < 8 && (inb(0x64) & 0x21) == 0x01; k++) {
            int kp = key_poll();
            if (kp == 3 || kp == 27 || (ctrl_ && (kp == 'c' || kp == 'C' || kbase == 'c'))) { /* Ctrl+C / Esc */
                guard_is_exit = 1; guard_exit_code = (kp == 27) ? 0 : 130; guard_active = 0;
                guard_restore();
            }
        }
    }
    r3_cur.irq_switches++;
    r3_switch_thread(&r3_cur, f, 1);
}

/* Загрузка и запуск статического Linux x86_64 ELF64 (ET_EXEC или ET_DYN PIE) в Ring 3 с вытесняющей многопоточностью */
static int lx_exec_buf_argv(const u8 *data, u32 len, const char *path, int argc, const char *const *argv, char *err, int err_cap) {
    if (!ring3_ready) { elf_scpy(err, err_cap, "Ring 3 not initialized"); return -1; }
    if (!data || len < sizeof(struct elf64_ehdr)) { elf_scpy(err, err_cap, "too small for ELF64"); return -2; }
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)data;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != ELFCLASS64 || eh->e_machine != EM_X86_64) {
        elf_scpy(err, err_cap, "not an x86_64 ELF64 binary"); return -3;
    }
    int is_pie = (eh->e_type == ET_DYN);
    if (eh->e_type != 2 && eh->e_type != ET_DYN) {
        elf_scpy(err, err_cap, "unsupported ELF64 type"); return -4;
    }
    u64 load_bias = is_pie ? R3_PIE_BASE : 0ULL;
    u64 entry_va = load_bias + eh->e_entry;
    if (!r3_va_ok(entry_va, 1)) { elf_scpy(err, err_cap, "ELF entry outside user VA"); return -4; }

    if (r3_vmm_create(&r3_cur) < 0) { r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "VMM OOM"); return -5; }
    r3_scpy(r3_cur.exe_path, sizeof r3_cur.exe_path, (path && *path) ? path : "/bin/linux_app");

    u64 max_end = R3_BRK_BASE;
    u64 phdr_va = 0, dyn_va = 0, dyn_sz = 0;
    u64 tls_off = 0, tls_va = 0, tls_fsz = 0, tls_msz = 0;
    for (u16 i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(data + eh->e_phoff + (u64)i * eh->e_phentsize);
        if (ph->p_type == PT_DYNAMIC) { dyn_va = load_bias + ph->p_vaddr; dyn_sz = ph->p_memsz; continue; }
        if (ph->p_type == LX_PT_TLS) { tls_off = ph->p_offset; tls_va = ph->p_vaddr; tls_fsz = ph->p_filesz; tls_msz = ph->p_memsz; continue; }
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        u64 seg_va = load_bias + ph->p_vaddr;
        if (!r3_va_ok(seg_va, ph->p_memsz) || ph->p_filesz > ph->p_memsz || ph->p_offset + ph->p_filesz > (u64)len) {
            r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "invalid PT_LOAD user bounds"); return -6;
        }
        if (ph->p_offset <= eh->e_phoff && eh->e_phoff < ph->p_offset + ph->p_filesz)
            phdr_va = seg_va + (eh->e_phoff - ph->p_offset);
        if (r3_vmm_copy_to_user(&r3_cur, seg_va, data + ph->p_offset, ph->p_filesz) < 0 ||
            (ph->p_memsz > ph->p_filesz && r3_vmm_copy_to_user(&r3_cur, seg_va + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz) < 0)) {
            r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "VMM map failed"); return -7;
        }
        u64 end_va = (seg_va + ph->p_memsz + 4095ULL) & ~4095ULL;
        if (end_va > max_end) max_end = end_va;
    }
    r3_cur.brk_base = max_end;
    r3_cur.brk_cur  = max_end;

    /* Загружаем DT_NEEDED (.so / SDL2) и применяем R_X86_64_RELATIVE / GLOB_DAT / JUMP_SLOT / 64 релокации */
    if (dyn_va && dyn_sz >= 16) {
        r3_dyn_relocate_obj(&r3_cur, load_bias, dyn_va, dyn_sz);
    }

    /* Отображаем пользовательский стек (64 КБ) + кладём Linux ABI: argc, argv[], envp[], auxv[] */
    for (u32 i = 1; i <= R3_STACK_PAGES; i++) {
        if (!r3_vmm_map_page(&r3_cur, R3_STACK_TOP - (u64)i * 4096ULL)) {
            r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "stack OOM"); return -8;
        }
    }
    u64 sp = R3_STACK_TOP - 32ULL;
    /* 16 случайных байт для AT_RANDOM */
    u8 rand16[16];
    for (int i = 0; i < 16; i++) rand16[i] = (u8)((rnd() ^ rdtsc32()) & 0xFFu);
    sp -= 16ULL;
    u64 rand_va = sp;
    r3_copy_to_user(&r3_cur, rand_va, rand16, 16);

    const char *envs[3] = { "HOME=/home", "PATH=/bin", "TERM=xterm" };
    u64 env_vas[3];
    for (int i = 0; i < 3; i++) {
        u64 ln = (u64)r3_slen(envs[i]) + 1ULL;
        sp -= ln;
        env_vas[i] = sp;
        r3_copy_to_user(&r3_cur, sp, envs[i], ln);
    }
    if (argc < 1) argc = 1;
    if (argc > 12) argc = 12;
    u64 arg_vas[12];
    for (int i = 0; i < argc; i++) {
        const char *s = (argv && argv[i]) ? argv[i] : r3_cur.exe_path;
        u64 ln = (u64)r3_slen(s) + 1ULL;
        sp -= ln;
        arg_vas[i] = sp;
        r3_copy_to_user(&r3_cur, sp, s, ln);
    }
    sp &= ~15ULL;

    /* Формируем вектор [argc, argv..., 0, envp..., 0, auxv..., 0, 0] (выровнено по 16 байт) */
    u64 vec[64];
    int vn = 0;
    vec[vn++] = (u64)argc;
    for (int i = 0; i < argc; i++) vec[vn++] = arg_vas[i];
    vec[vn++] = 0;
    for (int i = 0; i < 3; i++) vec[vn++] = env_vas[i];
    vec[vn++] = 0;
    /* auxv */
    vec[vn++] = 6;  vec[vn++] = 4096;          /* AT_PAGESZ */
    vec[vn++] = 3;  vec[vn++] = phdr_va;       /* AT_PHDR */
    vec[vn++] = 4;  vec[vn++] = eh->e_phentsize; /* AT_PHENT */
    vec[vn++] = 5;  vec[vn++] = eh->e_phnum;   /* AT_PHNUM */
    vec[vn++] = 9;  vec[vn++] = entry_va;      /* AT_ENTRY */
    vec[vn++] = 25; vec[vn++] = rand_va;       /* AT_RANDOM */
    vec[vn++] = 0;  vec[vn++] = 0;             /* AT_NULL */
    if (vn & 1) sp -= 8ULL;
    sp -= (u64)vn * 8ULL;
    r3_copy_to_user(&r3_cur, sp, vec, (u64)vn * 8ULL);

    /* Инициализируем Variant II TLS + glibc TCB (%fs:0, %fs:0x28 canary) и FPU/SSE главного потока */
    const u8 *tls_img = (tls_fsz > 0 && tls_off + tls_fsz <= (u64)len) ? (data + tls_off) : 0;
    u64 main_fs = r3_setup_main_tls(&r3_cur, tls_img, tls_va, tls_fsz, tls_msz, load_bias);
    if (!main_fs) { r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "TLS OOM"); return -8; }
    r3_fxsave(r3_cur.threads[0].fxstate);
    r3_enter_fs = main_fs;

#ifdef NET_H
    void (*prev_udp_hook)(u32, u16, u16, const u8 *, int) = net_udp_rx_hook;
    net_udp_rx_hook = r3_net_udp_rx;
#endif
    r3_enter_cr3 = (u64)(uintptr_t)r3_cur.pml4;
    r3_enter_rip = entry_va;
    r3_enter_rsp = sp;
#if defined(GFX_H) && !defined(RING3_NO_HW)
    r3_gui_tty_reset();
#endif
    guard_is_exit = 0; guard_exit_code = -1; guard_vec = 0;
    guard_active = 1;
    r3_pic_start();
    if (guard_save() == 0) {
        ring3_enter();
    }
    r3_pic_stop();
    guard_active = 0;
#ifdef NET_H
    net_udp_rx_hook = prev_udp_hook;
#endif
    int rc;
    if (guard_is_exit) rc = guard_exit_code;
    else {
        u64 r0 = 0;
        if (guard_rsp) r3_copy_from_user(&r3_cur, &r0, guard_rsp, 8);
        guard_ret0 = r0;
        guard_syscalls = r3_cur.syscalls_cnt;
        guard_unres = r3_cur.unres_cnt;
        elf_scpy(err, err_cap, "Ring 3 fault caught & isolated");
        rc = -100 - (int)guard_vec;
    }
    r3_vmm_destroy(&r3_cur);
    return rc;
}

static int lx_exec_buf(const u8 *data, u32 len, const char *name, char *err, int err_cap) __attribute__((unused));
static int lx_exec_buf(const u8 *data, u32 len, const char *name, char *err, int err_cap) {
    const char *av[1] = { (name && *name) ? name : "/bin/linux_app" };
    return lx_exec_buf_argv(data, len, av[0], 1, av, err, err_cap);
}
#endif

#endif
