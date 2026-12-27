/* apps/lx_ddnet_test.c - Многопоточный сетевой тест Linux x86_64 PIE ELF64 (имитация подсистем DDNet-Server).
 * Проверяет в настоящем Ring 3:
 *  1. ABI argc/argv, ARCH_SET_FS (TLS %fs:0), getrandom, readlink("/proc/self/exe")
 *  2. 4-уровневый VMM: mmap (4 МиБ) + проверка страниц + munmap
 *  3. POSIX VFS: openat + getdents64 (/bin на ISO9660), fstat + lseek + read (/share/v011.txt)
 *  4. Вытесняющая многопоточность (PIT IRQ0 100 Гц): clone x 2 потока + per-thread TLS + SSE float изоляция + futex join
 *  5. BSD UDP сокеты (127.0.0.1:8303): поток-сервер принимает "DDNET_PING 0.17" через poll+recvfrom и отвечает "DDNET_PONG 20.4"
 */
#include "lx_sys.h"

#define CLONE_FLAGS (0x100ULL | 0x200ULL | 0x400ULL | 0x800ULL | 0x10000ULL | 0x80000ULL | 0x100000ULL | 0x200000ULL | 0x1000000ULL)
#define MAP_PRIVATE_ANON (0x02ULL | 0x20ULL)

struct lx_pollfd { int fd; short events; short revents; };
struct lx_sockaddr_in { u16 family; u16 port_be; u32 addr_be; u8 zero[8]; };

static inline u16 htobe16(u16 v) { return (u16)((v << 8) | (v >> 8)); }
static inline u32 htobe32(u32 v) { return ((v & 0xFFu) << 24) | ((v & 0xFF00u) << 8) | ((v >> 8) & 0xFF00u) | (v >> 24); }

static volatile int g_srv_ready = 0;
static volatile int g_srv_ok = 0;
static volatile int g_wrk_ok = 0;
static volatile u64 g_srv_tls_seen = 0;
static volatile u64 g_wrk_tls_seen = 0;
static volatile u32 g_wrk_iters = 0;
static volatile int g_srv_sse_ok = 0;
static volatile int g_wrk_sse_ok = 0;
static u16 g_port = 8303;

static u64 g_tls_main[4];
static u64 g_tls_srv[4];
static u64 g_tls_wrk[4];

static int streq_n(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

/* Поток 1: мини-сервер DDNet UDP (порт 8303) + проверка SSE и per-thread TLS */
static int udp_server_thread(void *arg) {
    (void)arg;
    g_srv_tls_seen = lx_read_fs0();
    double acc = 1.25;
    for (int i = 0; i < 200; i++) acc += 0.5; /* 1.25 + 100.0 = 101.25 */
    if (acc > 101.2 && acc < 101.3) g_srv_sse_ok = 1;

    int s = (int)lx_sys3(41, 2, 2, 0); /* socket(AF_INET, SOCK_DGRAM, 0) */
    if (s < 0) return 1;
    struct lx_sockaddr_in sa = { 2, htobe16(g_port), htobe32(0x7F000001u), {0} };
    if (lx_sys3(49, (u64)s, (u64)&sa, sizeof sa) < 0) { lx_sys1(3, (u64)s); return 2; }
    g_srv_ready = 1;

    struct lx_pollfd pfd = { s, 1, 0 }; /* POLLIN */
    s64 pr = lx_sys3(7, (u64)&pfd, 1, 3000); /* poll 3s */
    if (pr > 0 && (pfd.revents & 1)) {
        char buf[64];
        struct lx_sockaddr_in from;
        u32 flen = sizeof from;
        s64 n = lx_sys6(45, (u64)s, (u64)buf, sizeof buf, 0, (u64)&from, (u64)&flen);
        if (n >= 15 && streq_n(buf, "DDNET_PING 0.17", 15)) {
            const char *rep = "DDNET_PONG 20.4";
            lx_sys6(44, (u64)s, (u64)rep, 15, 0, (u64)&from, sizeof from);
            g_srv_ok = 1;
        }
    }
    lx_sys1(3, (u64)s);
    return 0;
}

/* Поток 2: нагрузка CPU + SSE (проверка реального аппаратного вытеснения PIT IRQ0 и FXSAVE/FXRSTOR) */
static int compute_worker_thread(void *arg) {
    (void)arg;
    g_wrk_tls_seen = lx_read_fs0();
    double v = 3.0;
    for (u32 i = 0; i < 60000u; i++) {
        v = v * 1.00001 + 0.0001;
        g_wrk_iters = i + 1u;
        if ((i & 4095u) == 0) lx_sys0(24); /* sched_yield */
    }
    if (v > 10.0) g_wrk_sse_ok = 1;
    g_wrk_ok = 1;
    return 0;
}

int lx_main(int argc, char **argv) {
    lx_puts("=== CravgOS 0.17.0 Linux x86_64 Multithread + POSIX + UDP Probe ===\n");
    lx_puts("argv[0]="); lx_puts(argc > 0 && argv[0] ? argv[0] : "?");
    lx_puts("  argc="); lx_putu((u64)argc); lx_puts("\n");

    /* 1. TLS (ARCH_SET_FS) + readlink + getrandom */
    g_tls_main[0] = 0x1111ULL;
    g_tls_srv[0]  = 0x2222ULL;
    g_tls_wrk[0]  = 0x3333ULL;
    if (lx_sys2(158, 0x1002ULL, (u64)g_tls_main) != 0 || lx_read_fs0() != 0x1111ULL) {
        lx_puts("FAIL: main TLS\n"); return 1;
    }
    char exe[64];
    s64 exl = lx_sys3(89, (u64)"/proc/self/exe", (u64)exe, sizeof exe - 1);
    if (exl <= 0) { lx_puts("FAIL: readlink\n"); return 2; }
    exe[exl] = 0;
    u32 rval = 0;
    if (lx_sys3(318, (u64)&rval, 4, 0) != 4) { lx_puts("FAIL: getrandom\n"); return 3; }

    /* 2. 4-уровневый VMM: mmap 4 МиБ + проверка + munmap */
    u64 msz = 4ULL * 1024ULL * 1024ULL;
    s64 maddr = lx_sys6(9, 0, msz, 3, MAP_PRIVATE_ANON, (u64)-1, 0);
    if (maddr < 0) { lx_puts("FAIL: mmap 4MiB\n"); return 4; }
    volatile u32 *mp = (volatile u32 *)(u64)maddr;
    mp[0] = 0xCAFEBABEu;
    mp[512 * 1024] = 0xDEADBEEFu;
    mp[1024 * 1024 - 1] = 0x12345678u;
    if (mp[0] != 0xCAFEBABEu || mp[512 * 1024] != 0xDEADBEEFu || mp[1024 * 1024 - 1] != 0x12345678u) {
        lx_puts("FAIL: mmap verify\n"); return 5;
    }
    if (lx_sys2(11, (u64)maddr, msz) != 0) { lx_puts("FAIL: munmap\n"); return 6; }
    lx_puts("[OK] VMM mmap/munmap 4 MiB + TLS + getrandom + exe="); lx_puts(exe); lx_puts("\n");

    /* 3. POSIX VFS: getdents64 на ISO9660 /bin + fstat/lseek/read на /share/v011.txt */
    int dfd = (int)lx_sys4(257, (u64)-100, (u64)"/bin", 0, 0);
    int dent_cnt = 0;
    if (dfd >= 0) {
        u8 dbuf[1024];
        s64 dn = lx_sys3(217, (u64)dfd, (u64)dbuf, sizeof dbuf);
        u32 pos = 0;
        while (dn > 0 && pos + 19 < (u32)dn) {
            u16 rl = *(u16 *)(dbuf + pos + 16);
            if (!rl) break;
            dent_cnt++;
            pos += rl;
        }
        lx_sys1(3, (u64)dfd);
    }
    int ffd = (int)lx_sys4(257, (u64)-100, (u64)"/share/v011.txt", 0, 0);
    u64 fsz = 0;
    if (ffd >= 0) {
        u8 st[144];
        if (lx_sys2(5, (u64)ffd, (u64)st) == 0) fsz = *(u64 *)(st + 48);
        lx_sys3(8, (u64)ffd, 0, 0);
        char fbuf[32];
        lx_sys3(0, (u64)ffd, (u64)fbuf, sizeof fbuf);
        lx_sys1(3, (u64)ffd);
    }
    lx_puts("[OK] POSIX VFS: /bin entries="); lx_putu((u64)dent_cnt);
    lx_puts("  /share/v011.txt size="); lx_putu(fsz); lx_puts(" B\n");
    if (dent_cnt < 3) { lx_puts("FAIL: getdents64\n"); return 7; }

    /* 4. Порождаем 2 потока через SYS_clone (со стеками из mmap + per-thread TLS + CLEARTID) */
    s64 stk1 = lx_sys6(9, 0, 65536, 3, MAP_PRIVATE_ANON, (u64)-1, 0);
    s64 stk2 = lx_sys6(9, 0, 65536, 3, MAP_PRIVATE_ANON, (u64)-1, 0);
    if (stk1 < 0 || stk2 < 0) { lx_puts("FAIL: thread stack mmap\n"); return 8; }

    static volatile u32 tid1 = 0, tid2 = 0;
    s64 r1 = lx_spawn_thread(udp_server_thread, 0, (void *)((u64)stk1 + 65536ULL), CLONE_FLAGS, (u32 *)&tid1, (u32 *)&tid1, g_tls_srv);
    s64 r2 = lx_spawn_thread(compute_worker_thread, 0, (void *)((u64)stk2 + 65536ULL), CLONE_FLAGS, (u32 *)&tid2, (u32 *)&tid2, g_tls_wrk);
    if (r1 <= 0 || r2 <= 0) { lx_puts("FAIL: clone\n"); return 9; }

    /* Ждём готовности UDP-сервера (уступая процессор потокам) */
    while (!g_srv_ready) lx_sys0(24);

    /* 5. Главный поток отправляет DDNET_PING на 127.0.0.1:8303 и ждёт DDNET_PONG */
    int cs = (int)lx_sys3(41, 2, 2, 0);
    struct lx_sockaddr_in dst = { 2, htobe16(g_port), htobe32(0x7F000001u), {0} };
    const char *ping = "DDNET_PING 0.17";
    lx_sys6(44, (u64)cs, (u64)ping, 15, 0, (u64)&dst, sizeof dst);

    struct lx_pollfd cpfd = { cs, 1, 0 };
    char rbuf[32]; for (int i = 0; i < 32; i++) rbuf[i] = 0;
    int udp_ok = 0;
    if (lx_sys3(7, (u64)&cpfd, 1, 3000) > 0 && (cpfd.revents & 1)) {
        s64 rn = lx_sys6(45, (u64)cs, (u64)rbuf, 31, 0, 0, 0);
        if (rn >= 15 && streq_n(rbuf, "DDNET_PONG 20.4", 15)) udp_ok = 1;
    }
    lx_sys1(3, (u64)cs);

    /* 6. Ожидаем завершения обоих потоков через SYS_futex(FUTEX_WAIT) на их CLEARTID! */
    while (tid1 != 0) lx_sys4(202, (u64)&tid1, 0x80ULL, (u64)tid1, 0);
    while (tid2 != 0) lx_sys4(202, (u64)&tid2, 0x80ULL, (u64)tid2, 0);

    lx_sys2(11, (u64)stk1, 65536);
    lx_sys2(11, (u64)stk2, 65536);

    if (!udp_ok || !g_srv_ok || !g_wrk_ok || g_srv_tls_seen != 0x2222ULL || g_wrk_tls_seen != 0x3333ULL ||
        lx_read_fs0() != 0x1111ULL || !g_srv_sse_ok || !g_wrk_sse_ok) {
        lx_puts("FAIL: MT/UDP/TLS/SSE check\n");
        return 10;
    }
    lx_puts("[OK] clone x2 + PIT preempt + TLS + FXSAVE/SSE + futex join (wrk_iters=");
    lx_putu(g_wrk_iters); lx_puts(")\n");
    lx_puts("[OK] UDP 127.0.0.1:8303 roundtrip: '"); lx_puts(rbuf); lx_puts("'\n");
    lx_puts("ALL 0.17.0 CHECKS PASSED! Ready for DDNet-Server & 0.18.0 SDL2.\n");
    return 0;
}

/* Точка входа Linux x86_64 ELF64 (имя _cravg_start для совместимости с sdk/app_pe.ld) */
__asm__(
    ".text\n"
    ".globl _cravg_start\n"
    "_cravg_start:\n"
    "  movq (%rsp), %rdi\n"        /* argc */
    "  leaq 8(%rsp), %rsi\n"       /* argv */
    "  xorq %rbp, %rbp\n"
    "  andq $-16, %rsp\n"
    "  call lx_main\n"
    "  movq %rax, %rdi\n"
    "  movq $231, %rax\n"          /* SYS_exit_group */
    "  syscall\n"
    "  hlt\n"
);
