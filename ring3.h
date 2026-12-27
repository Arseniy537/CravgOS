/* ring3.h - Изоляция процессов в CravgOS 0.16.0:
 *  - 64-битная GDT с User Code/Data (Ring 3, 0x23/0x1B) + 64-битный TSS (RSP0)
 *  - MSR IA32_EFER.SCE / IA32_STAR / IA32_LSTAR / IA32_FMASK для инструкции syscall/sysret
 *  - Виртуальная память (VMM): изолированные таблицы PML4 с приватными 4 КБ User-страницами
 *    в диапазоне 0x00400000..0x007FFFFF (ядро защищено как supervisor-only)
 *  - Диспетчер Linux x86_64 syscalls (read/write/open/close/brk/getpid/exit/uname/clock_gettime)
 *  - Загрузчик статических Linux x86_64 ELF64 бинарников в Ring 3 (lxrun)
 */
#ifndef RING3_H
#define RING3_H

/* Флаги PTE x86_64 */
#define PTE_P  0x001ULL
#define PTE_W  0x002ULL
#define PTE_U  0x004ULL
#define PTE_PS 0x080ULL

/* Константы адресного пространства пользователя (4 МиБ на процесс: 0x400000..0x7FFFFF) */
#define R3_USER_BASE   0x00400000ULL
#define R3_USER_LIMIT  0x00800000ULL
#define R3_BRK_BASE    0x00600000ULL
#define R3_STACK_TOP   0x007FF000ULL
#define R3_STACK_PAGES 8u
#define R3_MAX_PAGES   128u

/* Linux x86_64 syscall numbers */
#define LX_SYS_read          0
#define LX_SYS_write         1
#define LX_SYS_open          2
#define LX_SYS_close         3
#define LX_SYS_brk           12
#define LX_SYS_getpid        39
#define LX_SYS_exit          60
#define LX_SYS_uname         63
#define LX_SYS_clock_gettime 228
#define LX_SYS_exit_group    231

struct syscall_frame {
    u64 rax, rdi, rsi, rdx, r10, r8, r9;
    u64 rbx, rbp, r12, r13, r14, r15;
    u64 rip, rflags;
};

/* Реестр защищённого восстановления при падениях и SYS_exit */
#ifndef GUARD_VARS_DEFINED
static volatile int guard_active = 0;
static volatile int guard_is_exit = 0;
static volatile int guard_exit_code = 0;
static volatile u64 guard_vec = 0, guard_err = 0, guard_rip = 0, guard_cr2 = 0;
#endif
static volatile int ring3_ready = 0;

struct r3_proc {
    int active;
    u32 pid;
    u64 *pml4;
    u64 *pdpt;
    u64 *pd0;
    u64 *pt_lo; /* 0x400000..0x5FFFFF */
    u64 *pt_hi; /* 0x600000..0x7FFFFF */
    void *pages[R3_MAX_PAGES];
    u32 npages;
    u64 brk_cur;
    int fds[8]; /* -1 = закрыт, >=0 = индекс узла RAMFS */
    u32 fd_off[8];
};

static struct r3_proc r3_cur;
static u32 r3_next_pid = 100;

#ifndef RING3_NO_HW
extern int  guard_save(void);
extern void guard_restore(void) __attribute__((noreturn));
extern void ring3_enter(void) __attribute__((noreturn));
extern void syscall_entry(void);
extern u64  r3_enter_cr3, r3_enter_rip, r3_enter_rsp, r3_user_rsp, r3_kern_rsp;

static u8 r3_kstack[8192] __attribute__((aligned(16)));
static u8 r3_tss[104] __attribute__((aligned(16)));
static u64 r3_gdt[7] __attribute__((aligned(16)));

static void r3_wrmsr(u32 msr, u64 val) {
    __asm__ volatile("wrmsr" : : "c"(msr), "a"((u32)val), "d"((u32)(val >> 32)));
}
static u64 r3_rdmsr(u32 msr) {
    u32 lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((u64)hi << 32) | lo;
}

static void ring3_init(void) {
    for (unsigned i = 0; i < sizeof r3_tss; i++) r3_tss[i] = 0;
    /* TSS.RSP0 (смещение 4) = вершина ядерного стека прерываний из Ring 3 */
    u64 ksp = (u64)(uintptr_t)(r3_kstack + sizeof r3_kstack);
    *(u64 *)(r3_tss + 4) = ksp;
    *(u16 *)(r3_tss + 102) = (u16)sizeof r3_tss;
    r3_kern_rsp = ksp;

    /* GDT: 0x00 Null, 0x08 KCode64, 0x10 KData64, 0x18 UData64, 0x20 UCode64, 0x28..0x37 TSS64 */
    r3_gdt[0] = 0;
    r3_gdt[1] = 0x00209A0000000000ULL; /* 0x08 Kernel CS */
    r3_gdt[2] = 0x0000920000000000ULL; /* 0x10 Kernel DS */
    r3_gdt[3] = 0x0000F20000000000ULL; /* 0x18 User DS (sel 0x1B) */
    r3_gdt[4] = 0x0020FA0000000000ULL; /* 0x20 User CS (sel 0x23) */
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

    /* Настраиваем MSR для syscall / sysret */
    u64 efer = r3_rdmsr(0xC0000080u);
    r3_wrmsr(0xC0000080u, efer | 1ULL); /* IA32_EFER.SCE = 1 */
    /* STAR[47:32] = 0x0008 (syscall CS=0x08, SS=0x10), STAR[63:48] = 0x0010 (sysret SS=0x1B, CS=0x23) */
    r3_wrmsr(0xC0000081u, (0x0010ULL << 48) | (0x0008ULL << 32));
    r3_wrmsr(0xC0000082u, (u64)(uintptr_t)syscall_entry);
    r3_wrmsr(0xC0000084u, 0x200ULL); /* FMASK: сбрасываем IF при входе в syscall */
    ring3_ready = 1;
}
#endif

static void r3_zero_page(void *p) {
    u64 *q = (u64 *)p;
    for (int i = 0; i < 512; i++) q[i] = 0;
}

static int r3_vmm_create(struct r3_proc *pr) {
    for (unsigned i = 0; i < sizeof(*pr); i++) ((u8 *)pr)[i] = 0;
    for (int i = 0; i < 8; i++) pr->fds[i] = -1;
    pr->pml4  = (u64 *)kmalloc_aligned(4096, 4096);
    pr->pdpt  = (u64 *)kmalloc_aligned(4096, 4096);
    pr->pd0   = (u64 *)kmalloc_aligned(4096, 4096);
    pr->pt_lo = (u64 *)kmalloc_aligned(4096, 4096);
    pr->pt_hi = (u64 *)kmalloc_aligned(4096, 4096);
    if (!pr->pml4 || !pr->pdpt || !pr->pd0 || !pr->pt_lo || !pr->pt_hi) return -1;
    r3_zero_page(pr->pml4); r3_zero_page(pr->pdpt); r3_zero_page(pr->pd0);
    r3_zero_page(pr->pt_lo); r3_zero_page(pr->pt_hi);

    /* Отображаем 0..4 ГиБ как supervisor-only (PTE_P|PTE_W|PTE_PS), кроме PDE 2 и 3 (4..8 МиБ -> User PT) */
    pr->pml4[0] = ((u64)(uintptr_t)pr->pdpt) | PTE_P | PTE_W | PTE_U;
    pr->pdpt[0] = ((u64)(uintptr_t)pr->pd0)  | PTE_P | PTE_W | PTE_U;
#ifndef RING3_NO_HW
    /* 1..4 ГиБ переиспользуем ядерные PD1..PD3 (0x4000..0x6000) как supervisor-only */
    pr->pdpt[1] = 0x4000ULL | PTE_P | PTE_W;
    pr->pdpt[2] = 0x5000ULL | PTE_P | PTE_W;
    pr->pdpt[3] = 0x6000ULL | PTE_P | PTE_W;
#endif
    for (u64 i = 0; i < 512; i++) pr->pd0[i] = (i * 0x200000ULL) | PTE_P | PTE_W | PTE_PS;
    pr->pd0[2] = ((u64)(uintptr_t)pr->pt_lo) | PTE_P | PTE_W | PTE_U; /* 0x400000..0x5FFFFF */
    pr->pd0[3] = ((u64)(uintptr_t)pr->pt_hi) | PTE_P | PTE_W | PTE_U; /* 0x600000..0x7FFFFF */
    pr->brk_cur = R3_BRK_BASE;
    pr->pid = r3_next_pid++;
    pr->active = 1;
    return 0;
}

static void *r3_vmm_map_page(struct r3_proc *pr, u64 va) {
    va &= ~0xFFFULL;
    if (va < R3_USER_BASE || va >= R3_USER_LIMIT) return 0;
    u64 *pt = (va < 0x600000ULL) ? pr->pt_lo : pr->pt_hi;
    u32 idx = (u32)((va >> 12) & 0x1FFu);
    if (pt[idx] & PTE_P) return (void *)(uintptr_t)(pt[idx] & ~0xFFFULL);
    if (pr->npages >= R3_MAX_PAGES) return 0;
    void *pg = kmalloc_aligned(4096, 4096);
    if (!pg) return 0;
    r3_zero_page(pg);
    pr->pages[pr->npages++] = pg;
    pt[idx] = ((u64)(uintptr_t)pg) | PTE_P | PTE_W | PTE_U;
    return pg;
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

static void r3_vmm_destroy(struct r3_proc *pr) {
    for (u32 i = 0; i < pr->npages; i++) if (pr->pages[i]) kfree_aligned(pr->pages[i]);
    if (pr->pt_hi) kfree_aligned(pr->pt_hi);
    if (pr->pt_lo) kfree_aligned(pr->pt_lo);
    if (pr->pd0)   kfree_aligned(pr->pd0);
    if (pr->pdpt)  kfree_aligned(pr->pdpt);
    if (pr->pml4)  kfree_aligned(pr->pml4);
    for (unsigned i = 0; i < sizeof(*pr); i++) ((u8 *)pr)[i] = 0;
}

static int r3_ptr_ok(u64 addr, u64 len) {
    return addr >= R3_USER_BASE && addr < R3_USER_LIMIT && len <= (R3_USER_LIMIT - addr);
}

/* Диспетчер Linux x86_64 syscalls (вызывается из syscall_entry в Ring 0 и из юнит-тестов) */
static u64 r3_syscall_core(struct r3_proc *pr, struct syscall_frame *f) {
    u64 num = f->rax, a1 = f->rdi, a2 = f->rsi, a3 = f->rdx;
    switch (num) {
        case LX_SYS_write: {
            if (!r3_ptr_ok(a2, a3)) return (u64)-14; /* EFAULT */
            const char *s = (const char *)(uintptr_t)a2;
            if (a1 == 1 || a1 == 2) {
                for (u64 i = 0; i < a3; i++) putc(s[i]);
                return a3;
            }
            if (a1 >= 3 && a1 < 8 && pr->fds[a1] >= 0) {
                int w = fs_write(pr->fds[a1], s, (int)a3, 1);
                return w >= 0 ? (u64)w : (u64)-5;
            }
            return (u64)-9; /* EBADF */
        }
        case LX_SYS_read: {
            if (!r3_ptr_ok(a2, a3)) return (u64)-14;
            if (a1 >= 3 && a1 < 8 && pr->fds[a1] >= 0) {
                int fi = pr->fds[a1];
                u32 rem = fsn[fi].size > pr->fd_off[a1] ? (fsn[fi].size - pr->fd_off[a1]) : 0;
                u32 n = (u32)a3 < rem ? (u32)a3 : rem;
                u8 *dst = (u8 *)(uintptr_t)a2;
                for (u32 i = 0; i < n; i++) dst[i] = fsdata[fi][pr->fd_off[a1] + i];
                pr->fd_off[a1] += n;
                return n;
            }
            return 0;
        }
        case LX_SYS_open: {
            if (!r3_ptr_ok(a1, 1)) return (u64)-14;
            const char *p = (const char *)(uintptr_t)a1;
            int fi = fs_resolve(p);
            if (fi < 0 && (a2 & 0x40)) fi = fs_create(p, 0); /* O_CREAT */
            if (fi < 0 || fsn[fi].dir) return (u64)-2; /* ENOENT */
            for (int fd = 3; fd < 8; fd++) {
                if (pr->fds[fd] < 0) { pr->fds[fd] = fi; pr->fd_off[fd] = 0; return (u64)fd; }
            }
            return (u64)-24; /* EMFILE */
        }
        case LX_SYS_close: {
            if (a1 >= 3 && a1 < 8 && pr->fds[a1] >= 0) { pr->fds[a1] = -1; pr->fd_off[a1] = 0; return 0; }
            return (u64)-9;
        }
        case LX_SYS_brk: {
            if (a1 == 0) return pr->brk_cur;
            if (a1 >= R3_BRK_BASE && a1 < R3_STACK_TOP - R3_STACK_PAGES * 4096ULL) {
                for (u64 pg = (pr->brk_cur + 4095ULL) & ~4095ULL; pg < a1; pg += 4096ULL) {
                    if (!r3_vmm_map_page(pr, pg)) return pr->brk_cur;
                }
                pr->brk_cur = a1;
            }
            return pr->brk_cur;
        }
        case LX_SYS_getpid: return pr->pid;
        case LX_SYS_uname: {
            if (!r3_ptr_ok(a1, 390)) return (u64)-14;
            char *u = (char *)(uintptr_t)a1;
            for (int i = 0; i < 390; i++) u[i] = 0;
            const char *fields[5] = {"Linux", "cravgos", "6.1.0-cravgos", "CravgOS " CRAVGOS_VERSION " Ring3", "x86_64"};
            for (int k = 0; k < 5; k++) {
                const char *s = fields[k];
                for (int i = 0; s[i] && i < 64; i++) u[k * 65 + i] = s[i];
            }
            return 0;
        }
        case LX_SYS_clock_gettime: {
            if (!r3_ptr_ok(a2, 16)) return (u64)-14;
            u64 us = now_us();
            u64 *ts = (u64 *)(uintptr_t)a2;
            ts[0] = us / 1000000ULL;
            ts[1] = (us % 1000000ULL) * 1000ULL;
            return 0;
        }
        case LX_SYS_exit:
        case LX_SYS_exit_group: {
            guard_is_exit = 1;
            guard_exit_code = (int)a1;
            guard_active = 0;
#ifndef RING3_NO_HW
            guard_restore();
#endif
            return 0;
        }
        default: return (u64)-38; /* ENOSYS */
    }
}

#ifndef RING3_NO_HW
u64 syscall_dispatch(struct syscall_frame *f) __attribute__((used));
u64 syscall_dispatch(struct syscall_frame *f) {
    return r3_syscall_core(&r3_cur, f);
}

/* Загрузка и запуск Linux x86_64 статического ELF64 в настоящем Ring 3 с изолированным PML4 */
static int lx_exec_buf(const u8 *data, u32 len, const char *name, char *err, int err_cap) {
    if (!ring3_ready) { elf_scpy(err, err_cap, "Ring 3 not initialized"); return -1; }
    if (!data || len < sizeof(struct elf64_ehdr)) { elf_scpy(err, err_cap, "too small for ELF64"); return -2; }
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)data;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != ELFCLASS64 || eh->e_machine != EM_X86_64) {
        elf_scpy(err, err_cap, "not an x86_64 ELF64 binary"); return -3;
    }
    if (eh->e_entry < R3_USER_BASE || eh->e_entry >= R3_USER_LIMIT) {
        elf_scpy(err, err_cap, "ELF entry outside user VA (0x400000..0x7FFFFF)"); return -4;
    }
    if (r3_vmm_create(&r3_cur) < 0) { r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "VMM OOM"); return -5; }

    for (u16 i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(data + eh->e_phoff + (u64)i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        if (ph->p_vaddr < R3_USER_BASE || ph->p_vaddr + ph->p_memsz > R3_USER_LIMIT ||
            ph->p_filesz > ph->p_memsz || ph->p_offset + ph->p_filesz > (u64)len) {
            r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "invalid PT_LOAD user bounds"); return -6;
        }
        if (r3_vmm_copy_to_user(&r3_cur, ph->p_vaddr, data + ph->p_offset, ph->p_filesz) < 0 ||
            (ph->p_memsz > ph->p_filesz && r3_vmm_copy_to_user(&r3_cur, ph->p_vaddr + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz) < 0)) {
            r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "VMM map failed"); return -7;
        }
    }

    /* Отображаем пользовательский стек и кладём Linux ABI (argc=1, argv[0], NULL, envp=NULL) */
    for (u32 i = 1; i <= R3_STACK_PAGES; i++) {
        if (!r3_vmm_map_page(&r3_cur, R3_STACK_TOP - (u64)i * 4096ULL)) {
            r3_vmm_destroy(&r3_cur); elf_scpy(err, err_cap, "stack OOM"); return -8;
        }
    }
    const char *nm = (name && *name) ? name : "linux_app";
    u64 nm_len = 0; while (nm[nm_len]) nm_len++;
    u64 arg0_va = R3_STACK_TOP - 64;
    r3_vmm_copy_to_user(&r3_cur, arg0_va, (const u8 *)nm, nm_len + 1);
    u64 init_stk[4] = { 1, arg0_va, 0, 0 }; /* argc=1, argv[0], NULL, envp=NULL */
    u64 user_sp = R3_STACK_TOP - 128;
    r3_vmm_copy_to_user(&r3_cur, user_sp, (const u8 *)init_stk, sizeof init_stk);

    r3_enter_cr3 = (u64)(uintptr_t)r3_cur.pml4;
    r3_enter_rip = eh->e_entry;
    r3_enter_rsp = user_sp;
    guard_is_exit = 0; guard_exit_code = -1; guard_vec = 0;
    guard_active = 1;
    if (guard_save() == 0) {
        ring3_enter();
    }
    guard_active = 0;
    int rc;
    if (guard_is_exit) {
        rc = guard_exit_code;
    } else {
        elf_scpy(err, err_cap, "Ring 3 fault caught & isolated");
        rc = -100 - (int)guard_vec;
    }
    r3_vmm_destroy(&r3_cur);
    return rc;
}
#endif

#endif
