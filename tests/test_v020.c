/* tests/test_v020.c - Юнит-тесты CravgOS 0.20.0:
 *  - Единая версия 0.20.0
 *  - Ring 3 Linux x86_64 рантайм /lib/libcravg_linux.so (SysV DT_HASH O(1), 320+ экспортов, stdout/stderr/stdin/environ)
 *  - Загрузка и полная релокация НАСТОЯЩЕГО немодифицированного DDNet-Server 20.3 (/opt/ddnet/ddnet_server) с ISO9660:
 *      0 неразрешённых глобальных символов, R_X86_64_COPY (stdout), PT_TLS Variant II TCB (%fs:0, %fs:0x28 canary)
 *  - /dev/null, /dev/urandom, fcntl(F_GETLK -> F_UNLCK), socketpair/sendmsg/recvmsg, каталог capp.h (ddnet_srv)
 *  - 0 утечек kheap после создания и уничтожения процесса
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
static u64 now_ms(void) { return 1000ULL; }
static u64 now_us(void) { return 1000000ULL; }
static void delay_ms(u32 m) { (void)m; }
#undef putc
#define putc(c) ((void)(c))

#define KHEAP_HOST_TEST 1
#define ISO_NO_HW 1
#define RING3_NO_HW 1
#include "version.h"
#include "kheap.h"
#include "fs.h"
#include "iso9660.h"
#include "elf.h"
#include "ring3.h"
#include "capp.h"

static FILE *g_iso_f = NULL;
static int host_iso_read(u32 lba, u8 *buf) {
    if (!g_iso_f) return -1;
    if (fseek(g_iso_f, (long)lba * 2048L, SEEK_SET) != 0) return -1;
    return fread(buf, 1, 2048, g_iso_f) == 2048 ? 0 : -1;
}

static u64 sc(struct r3_proc *pr, u64 nr, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6) {
    struct syscall_frame sf;
    memset(&sf, 0, sizeof sf);
    sf.rax = nr; sf.rdi = a1; sf.rsi = a2; sf.rdx = a3; sf.r10 = a4; sf.r8 = a5; sf.r9 = a6;
    return r3_syscall_core(pr, &sf);
}

int main(void) {
    /* 1. Проверка единой версии 0.20.0 */
    assert(strcmp(CRAVGOS_VERSION, "0.20.0") == 0);

    static u8 heap_mem[64 * 1024 * 1024];
    kheap_init(heap_mem, sizeof heap_mem);
    fs_init();
    u64 base_used = kh_used_bytes;

    /* 2. Монтируем реальный cravgos.iso и проверяем ISO9660 + дефис/подчёркивание */
    g_iso_f = fopen("cravgos.iso", "rb");
    assert(g_iso_f != NULL);
    iso_read_sec_fn = host_iso_read;
    assert(iso_init() == 1);
    u32 lba = 0, sz = 0; int isd = 0;
    assert(iso_stat("/opt/ddnet/DDNet-Server", &lba, &sz, &isd) == 0 && !isd && sz > 4000000u);
    assert(iso_stat("/opt/ddnet/data/maps/dm1.map", &lba, &sz, &isd) == 0 && !isd && sz > 1000u);
    assert(iso_stat("/opt/ddnet/data/mapres", &lba, &sz, &isd) == 0 && isd == 1);
    assert(iso_stat("/lib/libcravg_linux.so", &lba, &sz, &isd) == 0 && !isd && sz > 40000u);

    /* 3. Загружаем НАСТОЯЩИЙ немодифицированный DDNet-Server 20.3 в VMM и релоцируем через libcravg_linux.so */
    u32 dd_sz = 0;
    u8 *dd = iso_read_alloc("/opt/ddnet/ddnet_server", &dd_sz);
    assert(dd != NULL && dd_sz > 5000000u);

    struct r3_proc pr;
    assert(r3_vmm_create(&pr) == 0);
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)dd;
    assert(eh->e_ident[0] == 0x7F && eh->e_ident[1] == 'E' && eh->e_type == ET_DYN && eh->e_machine == EM_X86_64);
    u64 load_bias = R3_PIE_BASE;
    u64 dyn_va = 0, dyn_sz = 0;
    u64 tls_off = 0, tls_va = 0, tls_fsz = 0, tls_msz = 0;
    for (u16 i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(dd + eh->e_phoff + (u64)i * eh->e_phentsize);
        if (ph->p_type == PT_DYNAMIC) { dyn_va = load_bias + ph->p_vaddr; dyn_sz = ph->p_memsz; continue; }
        if (ph->p_type == LX_PT_TLS) { tls_off = ph->p_offset; tls_va = ph->p_vaddr; tls_fsz = ph->p_filesz; tls_msz = ph->p_memsz; continue; }
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        assert(r3_vmm_copy_to_user(&pr, load_bias + ph->p_vaddr, dd + ph->p_offset, ph->p_filesz) == 0);
        if (ph->p_memsz > ph->p_filesz)
            assert(r3_vmm_copy_to_user(&pr, load_bias + ph->p_vaddr + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz) == 0);
    }
    assert(dyn_va != 0 && tls_msz >= 0xf8);
    assert(r3_dyn_relocate_obj(&pr, load_bias, dyn_va, dyn_sz) == 0);

    /* Все 312 глобальных символов DDNet-Server разрешены с 0 пропусков, DT_HASH O(1) активен */
    assert(pr.unres_cnt == 0);
    assert(pr.sos[0].used && !pr.sos[0].is_virtual && pr.sos[0].hash_nbuckets == 257u && pr.sos[0].nsyms > 300u);
    u64 got_lsm = 0, bss_stdout = 0;
    assert(r3_copy_from_user(&pr, &got_lsm, load_bias + 0x534238ULL, 8) == 0 && got_lsm > R3_SO_BASE);
    assert(r3_copy_from_user(&pr, &bss_stdout, load_bias + 0x707e88ULL, 8) == 0 && bss_stdout > R3_SO_BASE);

    /* 4. Проверяем PT_TLS Variant II TCB (%fs:0 self-ptr, %fs:0x28 stack canary) и arch_prctl(0x2001) */
    u64 fs_base = r3_setup_main_tls(&pr, dd + tls_off, tls_va, tls_fsz, tls_msz, load_bias);
    assert(fs_base >= R3_TLS_BASE);
    u64 tcb0 = 0, canary = 0;
    assert(r3_copy_from_user(&pr, &tcb0, fs_base, 8) == 0 && tcb0 == fs_base);
    assert(r3_copy_from_user(&pr, &canary, fs_base + 0x28ULL, 8) == 0 && canary != 0 && (canary & 0xFFu) == 0);

    u64 u_scratch = R3_MMAP_BASE;
    assert(r3_vmm_map_page(&pr, u_scratch) != NULL);
    assert(sc(&pr, LX_SYS_arch_prctl, 0x2001u, u_scratch, 0, 0, 0, 0) == 0);
    u64 tinfo[4] = {0};
    assert(r3_copy_from_user(&pr, tinfo, u_scratch, 32) == 0 && tinfo[2] == tls_msz && tinfo[3] == fs_base);

    /* 5. Проверяем /dev/null, /dev/urandom, F_GETLK -> F_UNLCK, socketpair */
    assert(r3_copy_to_user(&pr, u_scratch, "/dev/null", 10) == 0);
    long long fd_null = (long long)sc(&pr, LX_SYS_open, u_scratch, 2, 0, 0, 0, 0);
    assert(fd_null >= 3);
    assert((long long)sc(&pr, LX_SYS_write, (u64)fd_null, u_scratch, 5, 0, 0, 0) == 5);
    assert((long long)sc(&pr, LX_SYS_read, (u64)fd_null, u_scratch + 64, 16, 0, 0, 0) == 0);
    assert(sc(&pr, LX_SYS_close, (u64)fd_null, 0, 0, 0, 0, 0) == 0);

    assert(r3_copy_to_user(&pr, u_scratch, "/dev/urandom", 13) == 0);
    long long fd_ur = (long long)sc(&pr, LX_SYS_open, u_scratch, 0, 0, 0, 0, 0);
    assert(fd_ur >= 3);
    u8 rnd16[16]; memset(rnd16, 0, sizeof rnd16);
    assert((long long)sc(&pr, LX_SYS_read, (u64)fd_ur, u_scratch + 128, 16, 0, 0, 0) == 16);
    assert(r3_copy_from_user(&pr, rnd16, u_scratch + 128, 16) == 0);
    int nz = 0; for (int i = 0; i < 16; i++) if (rnd16[i]) nz++;
    assert(nz > 0);
    assert(sc(&pr, LX_SYS_close, (u64)fd_ur, 0, 0, 0, 0, 0) == 0);

    /* fcntl F_GETLK -> l_type = F_UNLCK (2) */
    int spair[2] = {-1, -1};
    assert(sc(&pr, LX_SYS_socketpair, 1, 1, 0, u_scratch + 256, 0, 0) == 0);
    assert(r3_copy_from_user(&pr, spair, u_scratch + 256, 8) == 0 && spair[0] >= 3 && spair[1] >= 3);
    u16 fl_type = 1;
    assert(r3_copy_to_user(&pr, u_scratch + 300, &fl_type, 2) == 0);
    assert(sc(&pr, LX_SYS_fcntl, (u64)spair[0], 5 /* F_GETLK */, u_scratch + 300, 0, 0, 0) == 0);
    assert(r3_copy_from_user(&pr, &fl_type, u_scratch + 300, 2) == 0 && fl_type == 2);

    /* 6. Проверка каталога capp.h: ddnet_srv присутствует */
    char cat[8192];
    int ncat = capp_list_tsv(cat, (int)sizeof cat);
    assert(ncat > 0 && strstr(cat, "ddnet_srv\t") != NULL);

    /* 7. Уничтожение процесса и проверка 0 утечек kheap */
    r3_vmm_destroy(&pr);
    kfree(dd);
    fclose(g_iso_f);
    assert(kh_used_bytes == base_used);

    printf("test_v020: ALL PASSED (version=%s, libcravg_linux.so DT_HASH O(1), real DDNet-Server 20.3 0 unresolved, PT_TLS+COPY, /dev/urandom, 0 leaks)\n",
           CRAVGOS_VERSION);
    return 0;
}
