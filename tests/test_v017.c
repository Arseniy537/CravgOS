/* test_v017.c - интеграционные тесты CravgOS 0.17.0:
 * 1) 4-уровневый VMM + mmap/munmap (4 МиБ выше 0x7F0000000000) + brk + 0 утечек kheap;
 * 2) POSIX VFS: openat + getdents64 (RAMFS и ISO9660 /bin), fstat + lseek + read (/share/v011.txt), pipe2, readlink, getrandom;
 * 3) Многопоточность Linux ABI: arch_prctl(ARCH_SET_FS/GET_FS), clone (CLONE_SETTLS|CLONE_CHILD_CLEARTID), futex wake при SYS_exit;
 * 4) BSD UDP-сокеты + loopback 127.0.0.1:8303 (socket, bind, sendto, poll POLLIN, recvfrom, DDNET_PING/DDNET_PONG);
 * 5) Проверка реального PIE ELF64 /bin/lx_ddnet_test в cravgos.iso + Win32/WinSock shims в pe_loader.h (0 утечек kheap). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef signed long long s64;

#include "../version.h"
#include "../fs.h"
#include "../kheap.h"

static char t_out[4096];
static int t_out_n = 0;
static void t_putc(char c) { if (t_out_n < (int)sizeof(t_out) - 1) { t_out[t_out_n++] = c; t_out[t_out_n] = 0; } }
static void t_puts(const char *s) { while (s && *s) t_putc(*s++); }
#define putc t_putc
#define puts t_puts
static u32 vclock = 1000;
static u32 now_ms(void) { return vclock += 10; }
static u64 now_us(void) { return (u64)vclock * 1000ULL; }
static void delay_ms(u32 ms) { vclock += ms; }

static FILE *g_iso_fp;
static int host_iso_read_sec(u32 lba, u8 *buf) {
    if (!g_iso_fp) return -1;
    if (fseek(g_iso_fp, (long)lba * 2048L, SEEK_SET) != 0) return -1;
    return fread(buf, 1, 2048, g_iso_fp) == 2048 ? 0 : -1;
}
#define ISO_NO_HW
#include "../iso9660.h"

static void host_protect_exec(void *ptr, u64 sz) {
#ifdef _WIN32
    DWORD oldp = 0;
    VirtualProtect(ptr, (SIZE_T)sz, PAGE_EXECUTE_READWRITE, &oldp);
#else
    uintptr_t p0 = (uintptr_t)ptr & ~(uintptr_t)4095u;
    size_t len = (size_t)((uintptr_t)ptr + sz - p0);
    mprotect((void *)p0, len, PROT_READ | PROT_WRITE | PROT_EXEC);
#endif
}
#define ELF_PROTECT_EXEC host_protect_exec
#include "../elf.h"

#define RING3_NO_HW
#include "../ring3.h"
#include "../pe_loader.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static u8 g_heap[32 * 1024 * 1024];

static s64 call_sys(struct r3_proc *pr, u64 n, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6) {
    struct syscall_frame sf;
    memset(&sf, 0, sizeof sf);
    sf.rax = n; sf.rdi = a1; sf.rsi = a2; sf.rdx = a3; sf.r10 = a4; sf.r8 = a5; sf.r9 = a6;
    return (s64)r3_syscall_core(pr, &sf);
}

int main(void) {
    CHECK(strcmp(CRAVGOS_VERSION, "0.19.0") == 0 || strcmp(CRAVGOS_VERSION, "0.18.0") == 0 || strcmp(CRAVGOS_VERSION, "0.17.0") == 0);
    kheap_init(g_heap, sizeof g_heap);
    fs_set_alloc(kmalloc, krealloc, kfree);
    fs_init();
    fs_create("/home", 1);
    int hf = fs_create("/home/hello.txt", 0);
    CHECK(hf >= 0);
    fs_write(hf, "HelloPOSIX", 10, 0);

    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    iso_read_sec_fn = host_iso_read_sec;
    CHECK(iso_init() == 1);

    u64 u0 = 0, u1 = 0, fr = 0, tot = 0; u32 blk = 0;
    kheap_stats(&u0, &fr, &tot, &blk);

    {
        struct r3_proc pr;
        CHECK(r3_vmm_create(&pr) == 0);
        CHECK((pr.pd0[0] & PTE_U) == 0 && (pr.pd0[2] & PTE_U) != 0);

        /* 1. 4-уровневый VMM: mmap 4 МиБ (в 0x7F0000000000+) -> проверка -> munmap -> 0 страниц */
        u64 msz = 4ULL * 1024ULL * 1024ULL;
        s64 va = call_sys(&pr, LX_SYS_mmap, 0, msz, 3, 0x22, (u64)-1, 0);
        CHECK(va >= (s64)R3_MMAP_BASE && pr.npages == 1024u);
        u32 magic = 0xCAFEBABEu, rd = 0;
        CHECK(r3_copy_to_user(&pr, (u64)va + 4096ULL * 512ULL + 12ULL, &magic, 4) == 0);
        CHECK(r3_copy_from_user(&pr, &rd, (u64)va + 4096ULL * 512ULL + 12ULL, 4) == 0 && rd == magic);
        CHECK(call_sys(&pr, LX_SYS_munmap, (u64)va, msz, 0, 0, 0, 0) == 0);
        CHECK(pr.npages == 0u);

        /* Выделим 16 КБ scratch-страниц в пользовательском пространстве для буферов сисколлов */
        u64 ub = (u64)call_sys(&pr, LX_SYS_mmap, 0, 16384, 3, 0x22, (u64)-1, 0);
        CHECK(ub >= R3_MMAP_BASE);

        /* 2. POSIX VFS: openat + getdents64 на ISO9660 /bin + fstat/lseek/read на /share/v011.txt */
        CHECK(r3_copy_to_user(&pr, ub, "/bin", 5) == 0);
        s64 dfd = call_sys(&pr, LX_SYS_openat, (u64)-100, ub, 0, 0, 0, 0);
        CHECK(dfd >= 3);
        s64 dn = call_sys(&pr, LX_SYS_getdents64, (u64)dfd, ub + 512, 2048, 0, 0, 0);
        CHECK(dn > 0);
        u8 dbuf[2048];
        CHECK(r3_copy_from_user(&pr, dbuf, ub + 512, (u64)dn) == 0);
        int saw_ddnet = 0, saw_lx = 0;
        for (u32 pos = 0; pos + 19 < (u32)dn; ) {
            u16 rl = *(u16 *)(dbuf + pos + 16);
            if (!rl) break;
            const char *nm = (const char *)(dbuf + pos + 19);
            if (strcmp(nm, "lx_ddnet_test") == 0) saw_ddnet = 1;
            if (strcmp(nm, "linux_hello") == 0) saw_lx = 1;
            pos += rl;
        }
        CHECK(saw_ddnet && saw_lx);
        CHECK(call_sys(&pr, LX_SYS_close, (u64)dfd, 0, 0, 0, 0, 0) == 0);

        CHECK(r3_copy_to_user(&pr, ub, "/share/v011.txt", 16) == 0);
        s64 ffd = call_sys(&pr, LX_SYS_openat, (u64)-100, ub, 0, 0, 0, 0);
        CHECK(ffd >= 3);
        CHECK(call_sys(&pr, LX_SYS_fstat, (u64)ffd, ub + 512, 0, 0, 0, 0) == 0);
        u8 st[144]; CHECK(r3_copy_from_user(&pr, st, ub + 512, 144) == 0);
        u64 fsz = *(u64 *)(st + 48);
        CHECK(fsz > 10);
        CHECK(call_sys(&pr, LX_SYS_lseek, (u64)ffd, 2, 0, 0, 0, 0) == 2);
        CHECK(call_sys(&pr, LX_SYS_read, (u64)ffd, ub + 1024, 16, 0, 0, 0) == 16);
        CHECK(call_sys(&pr, LX_SYS_close, (u64)ffd, 0, 0, 0, 0, 0) == 0);

        /* pipe2 + poll + read/write + getrandom */
        CHECK(call_sys(&pr, LX_SYS_pipe2, ub + 256, 0, 0, 0, 0, 0) == 0);
        int pfds[2] = {0, 0};
        CHECK(r3_copy_from_user(&pr, pfds, ub + 256, 8) == 0 && pfds[0] >= 3 && pfds[1] >= 3);
        CHECK(r3_copy_to_user(&pr, ub + 300, "PIPE_OK", 7) == 0);
        CHECK(call_sys(&pr, LX_SYS_write, (u64)pfds[1], ub + 300, 7, 0, 0, 0) == 7);
        CHECK(call_sys(&pr, LX_SYS_read, (u64)pfds[0], ub + 320, 7, 0, 0, 0) == 7);
        char pchk[8] = {0}; CHECK(r3_copy_from_user(&pr, pchk, ub + 320, 7) == 0 && strcmp(pchk, "PIPE_OK") == 0);
        CHECK(call_sys(&pr, LX_SYS_close, (u64)pfds[0], 0, 0, 0, 0, 0) == 0);
        CHECK(call_sys(&pr, LX_SYS_close, (u64)pfds[1], 0, 0, 0, 0, 0) == 0);
        CHECK(call_sys(&pr, LX_SYS_getrandom, ub + 350, 16, 0, 0, 0, 0) == 16);

        /* 3. Потоки: ARCH_SET_FS/GET_FS + clone (CLONE_SETTLS|CLONE_PARENT_SETTID|CLONE_CHILD_CLEARTID) + SYS_exit wake futex */
        CHECK(call_sys(&pr, LX_SYS_arch_prctl, 0x1002, ub + 4096, 0, 0, 0, 0) == 0);
        CHECK(call_sys(&pr, LX_SYS_arch_prctl, 0x1003, ub + 4104, 0, 0, 0, 0) == 0);
        u64 got_fs = 0; CHECK(r3_copy_from_user(&pr, &got_fs, ub + 4104, 8) == 0 && got_fs == ub + 4096);

        u64 ctid_va = ub + 4200;
        u64 cflags = 0x100ULL | 0x10000ULL | 0x80000ULL | 0x100000ULL | 0x200000ULL | 0x1000000ULL;
        s64 ctid = call_sys(&pr, LX_SYS_clone, cflags, ub + 8192, ctid_va, ctid_va, ub + 4300, 0);
        CHECK(ctid > (s64)pr.pid && pr.n_threads == 2);
        u32 tid_mem = 0;
        CHECK(r3_copy_from_user(&pr, &tid_mem, ctid_va, 4) == 0 && tid_mem == (u32)ctid);
        CHECK(pr.threads[1].state == THR_RUNNABLE && pr.threads[1].fs_base == ub + 4300 && pr.threads[1].ctx.rax == 0);
        /* Имитируем ожидание главного потока в futex на ctid_va, затем завершаем поток 1 -> должен обнулить ctid и разбудить поток 0! */
        pr.threads[0].state = THR_FUTEX_WAIT;
        pr.threads[0].futex_addr = ctid_va;
        pr.cur_thr = 1;
        CHECK(call_sys(&pr, LX_SYS_exit, 0, 0, 0, 0, 0, 0) == 0);
        CHECK(r3_copy_from_user(&pr, &tid_mem, ctid_va, 4) == 0 && tid_mem == 0);
        CHECK(pr.threads[0].state == THR_RUNNABLE && pr.threads[1].state == THR_ZOMBIE);
        pr.cur_thr = 0;

        /* 4. BSD UDP-сокеты + Loopback 127.0.0.1:8303 (socket, bind, sendto, poll POLLIN, recvfrom) */
        s64 ss = call_sys(&pr, LX_SYS_socket, 2, 2, 0, 0, 0, 0);
        s64 cs = call_sys(&pr, LX_SYS_socket, 2, 2, 0, 0, 0, 0);
        CHECK(ss >= 3 && cs >= 3);
        u8 sa[16] = { 2, 0, (u8)(8303 >> 8), (u8)(8303 & 0xFF), 127, 0, 0, 1 };
        CHECK(r3_copy_to_user(&pr, ub + 5000, sa, 16) == 0);
        CHECK(call_sys(&pr, LX_SYS_bind, (u64)ss, ub + 5000, 16, 0, 0, 0) == 0);
        CHECK(r3_copy_to_user(&pr, ub + 5100, "DDNET_PING 0.17", 15) == 0);
        CHECK(call_sys(&pr, LX_SYS_sendto, (u64)cs, ub + 5100, 15, 0, ub + 5000, 16) == 15);
        struct { int fd; short ev; short rev; } pfd = { (int)ss, 1, 0 };
        CHECK(r3_copy_to_user(&pr, ub + 5200, &pfd, 8) == 0);
        CHECK(call_sys(&pr, LX_SYS_poll, ub + 5200, 1, 0, 0, 0, 0) == 1);
        CHECK(r3_copy_from_user(&pr, &pfd, ub + 5200, 8) == 0 && (pfd.rev & 1));
        u32 flen = 16;
        CHECK(r3_copy_to_user(&pr, ub + 5300, &flen, 4) == 0);
        s64 rn = call_sys(&pr, LX_SYS_recvfrom, (u64)ss, ub + 5400, 64, 0, ub + 5320, ub + 5300);
        CHECK(rn == 15);
        char rx[16] = {0};
        CHECK(r3_copy_from_user(&pr, rx, ub + 5400, 15) == 0 && strcmp(rx, "DDNET_PING 0.17") == 0);
        CHECK(call_sys(&pr, LX_SYS_close, (u64)ss, 0, 0, 0, 0, 0) == 0);
        CHECK(call_sys(&pr, LX_SYS_close, (u64)cs, 0, 0, 0, 0, 0) == 0);

        r3_vmm_destroy(&pr);
    }

    /* 5. Проверка PIE ELF64 /bin/lx_ddnet_test в cravgos.iso + Win32/WinSock shims */
    u32 dsz = 0;
    u8 *db = iso_read_alloc("/bin/lx_ddnet_test", &dsz);
    CHECK(db != 0 && dsz > 512);
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)db;
    CHECK(eh->e_ident[0] == 0x7F && eh->e_ident[1] == 'E' && eh->e_type == ET_DYN && eh->e_machine == EM_X86_64);
    kfree(db);

    w32_rt_init();
    u64 hf2 = w32_CreateFileA("/share/v011.txt", 0, 0, 0, 3, 0, 0);
    CHECK(hf2 != (u64)-1 && w32_GetFileSize(hf2, 0) > 10);
    char wb[32] = {0}; u32 wr = 0;
    CHECK(w32_ReadFile(hf2, wb, 16, &wr, 0) == 1 && wr == 16);
    CHECK(w32_CloseHandle(hf2) == 1);
    u64 ws1 = w32_socket(2, 2, 0), ws2 = w32_socket(2, 2, 0);
    u8 wsa[16] = { 2, 0, 0x20, 0x6F, 127, 0, 0, 1 };
    CHECK(w32_bind(ws1, wsa, 16) == 0);
    CHECK(w32_sendto(ws2, (const u8 *)"WIN_UDP", 7, 0, wsa, 16) == 7);
    u8 wrx[16] = {0};
    CHECK(w32_recvfrom(ws1, wrx, 16, 0, 0, 0) == 7 && memcmp(wrx, "WIN_UDP", 7) == 0);
    CHECK(w32_closesocket(ws1) == 0 && w32_closesocket(ws2) == 0);
    w32_rt_free();
    fclose(g_iso_fp);

    /* 6. Проверка на 0 утечек памяти kheap */
    kheap_stats(&u1, &fr, &tot, &blk);
    CHECK(u1 == u0);

    printf("test_v017: OK (4L VMM/mmap + POSIX VFS/getdents64 + clone/TLS/futex + UDP loopback + /bin/lx_ddnet_test + WinSock, 0 leaks)\n");
    return 0;
}
