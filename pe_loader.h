/* pe_loader.h - Загрузчик Windows PE32+ (.exe x86_64) и мини-слой совместимости Win32 (мини-Wine) для CravgOS 0.16.0.
 * Парсит MZ / PE32+ заголовки, мапит секции в kheap, применяет .reloc (DIR64),
 * связывает IAT с встроенными функциями kernel32.dll / msvcrt.dll и запускает под защитой Crash Guard. */
#ifndef PE_LOADER_H
#define PE_LOADER_H

static u16 pe_u16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static u32 pe_u32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u64 pe_u64(const u8 *p) { return (u64)pe_u32(p) | ((u64)pe_u32(p + 4) << 32); }

static int pe_ieq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return *a == 0 && *b == 0;
}

/* ---------- Win64 MS ABI shims (kernel32.dll + msvcrt.dll) ---------- */
#define WIN64_API __attribute__((ms_abi))

static u64 WIN64_API w32_GetStdHandle(u32 nStdHandle) {
    if (nStdHandle == (u32)-11) return 1; /* STD_OUTPUT_HANDLE */
    if (nStdHandle == (u32)-12) return 2; /* STD_ERROR_HANDLE */
    if (nStdHandle == (u32)-10) return 0; /* STD_INPUT_HANDLE */
    return (u64)-1;
}
static int WIN64_API w32_WriteFile(u64 hFile, const void *buf, u32 nBytes, u32 *nWritten, void *overlapped) {
    (void)overlapped;
    if ((hFile == 1 || hFile == 2) && buf) {
        const char *s = (const char *)buf;
        for (u32 i = 0; i < nBytes; i++) putc(s[i]);
        if (nWritten) *nWritten = nBytes;
        return 1;
    }
    if (nWritten) *nWritten = 0;
    return 0;
}
static int WIN64_API w32_WriteConsoleA(u64 hCon, const void *buf, u32 nChars, u32 *nWritten, void *res) {
    return w32_WriteFile(hCon, buf, nChars, nWritten, res);
}
static void WIN64_API w32_ExitProcess(u32 code) {
    guard_is_exit = 1;
    guard_exit_code = (int)code;
    guard_active = 0;
#ifndef RING3_NO_HW
    guard_restore();
#endif
}
static u32 WIN64_API w32_GetTickCount(void) { return now_ms(); }
static u64 WIN64_API w32_GetTickCount64(void) { return (u64)now_ms(); }
static void WIN64_API w32_Sleep(u32 ms) { delay_ms(ms); }
static u64 WIN64_API w32_GetProcessHeap(void) { return 0xCAFE0001ULL; }
static void *WIN64_API w32_HeapAlloc(u64 h, u32 flags, u64 sz) {
    (void)h;
    return (flags & 8u) ? kcalloc(1, sz) : kmalloc(sz); /* HEAP_ZERO_MEMORY = 8 */
}
static int WIN64_API w32_HeapFree(u64 h, u32 flags, void *p) { (void)h; (void)flags; kfree(p); return 1; }
static u32 WIN64_API w32_GetCurrentProcessId(void) { return 200; }
static const char *WIN64_API w32_GetCommandLineA(void) { return "win_app.exe"; }
static int WIN64_API w32_puts(const char *s) { if (s) { puts(s); putc('\n'); } return 0; }
static int WIN64_API w32_putchar(int c) { putc((char)c); return c; }
static void *WIN64_API w32_malloc(u64 sz) { return kmalloc(sz); }
static void WIN64_API w32_free(void *p) { kfree(p); }
static u64 WIN64_API w32_strlen(const char *s) { u64 n = 0; if (s) while (s[n]) n++; return n; }

static void *pe_resolve_import(const char *dll, const char *fn) {
    (void)dll;
    if (pe_ieq(fn, "GetStdHandle"))        return (void *)w32_GetStdHandle;
    if (pe_ieq(fn, "WriteFile"))           return (void *)w32_WriteFile;
    if (pe_ieq(fn, "WriteConsoleA"))       return (void *)w32_WriteConsoleA;
    if (pe_ieq(fn, "ExitProcess"))         return (void *)w32_ExitProcess;
    if (pe_ieq(fn, "GetTickCount"))        return (void *)w32_GetTickCount;
    if (pe_ieq(fn, "GetTickCount64"))      return (void *)w32_GetTickCount64;
    if (pe_ieq(fn, "Sleep"))               return (void *)w32_Sleep;
    if (pe_ieq(fn, "GetProcessHeap"))      return (void *)w32_GetProcessHeap;
    if (pe_ieq(fn, "HeapAlloc"))           return (void *)w32_HeapAlloc;
    if (pe_ieq(fn, "HeapFree"))            return (void *)w32_HeapFree;
    if (pe_ieq(fn, "GetCurrentProcessId")) return (void *)w32_GetCurrentProcessId;
    if (pe_ieq(fn, "GetCommandLineA"))     return (void *)w32_GetCommandLineA;
    if (pe_ieq(fn, "puts"))                return (void *)w32_puts;
    if (pe_ieq(fn, "putchar"))             return (void *)w32_putchar;
    if (pe_ieq(fn, "malloc"))              return (void *)w32_malloc;
    if (pe_ieq(fn, "free"))                return (void *)w32_free;
    if (pe_ieq(fn, "strlen"))              return (void *)w32_strlen;
    if (pe_ieq(fn, "exit") || pe_ieq(fn, "_exit")) return (void *)w32_ExitProcess;
    return 0;
}

static int pe_is_pe32plus(const u8 *data, u32 len) {
    if (!data || len < 0x100u || data[0] != 'M' || data[1] != 'Z') return 0;
    u32 pe_off = pe_u32(data + 0x3C);
    if (pe_off + 0xF8u > len) return 0;
    return data[pe_off] == 'P' && data[pe_off + 1] == 'E' && data[pe_off + 2] == 0 && data[pe_off + 3] == 0 &&
           pe_u16(data + pe_off + 4) == 0x8664u && pe_u16(data + pe_off + 24) == 0x20Bu;
}

static int pe_exec_buf(const u8 *data, u32 len, char *err, int err_cap) {
    if (!pe_is_pe32plus(data, len)) { elf_scpy(err, err_cap, "not a Windows x86_64 PE32+ (.exe)"); return -1; }
    u32 pe_off = pe_u32(data + 0x3C);
    u16 nsec   = pe_u16(data + pe_off + 6);
    u16 opt_sz = pe_u16(data + pe_off + 20);
    const u8 *opt = data + pe_off + 24;
    u32 entry_rva = pe_u32(opt + 16);
    u64 img_base  = pe_u64(opt + 24);
    u32 img_size  = pe_u32(opt + 56);
    u32 hdr_size  = pe_u32(opt + 60);
    u32 ndir      = pe_u32(opt + 108);
    if (img_size < 4096u || img_size > 16u * 1024u * 1024u || entry_rva >= img_size) {
        elf_scpy(err, err_cap, "invalid PE32+ image size/entry"); return -2;
    }

    u8 *mem = (u8 *)kmalloc_aligned(img_size, 4096u);
    if (!mem) { elf_scpy(err, err_cap, "out of kheap memory for PE32+"); return -3; }
    for (u32 i = 0; i < img_size; i++) mem[i] = 0;
    u32 hc = hdr_size < len ? hdr_size : len;
    if (hc > img_size) hc = img_size;
    for (u32 i = 0; i < hc; i++) mem[i] = data[i];

    /* Копируем секции */
    u32 sec_off = pe_off + 24u + (u32)opt_sz;
    for (u16 i = 0; i < nsec; i++) {
        if (sec_off + (u32)(i + 1) * 40u > len) break;
        const u8 *sh = data + sec_off + (u32)i * 40u;
        u32 va = pe_u32(sh + 12), rsz = pe_u32(sh + 16), roff = pe_u32(sh + 20);
        if (rsz > 0 && roff + rsz <= len && va + rsz <= img_size) {
            for (u32 k = 0; k < rsz; k++) mem[va + k] = data[roff + k];
        }
    }

    /* Применяем базовые релокации (.reloc, dir 5) */
    long long delta = (long long)((u64)(uintptr_t)mem - img_base);
    if (delta != 0 && ndir > 5) {
        u32 rel_rva = pe_u32(opt + 112 + 5 * 8);
        u32 rel_sz  = pe_u32(opt + 112 + 5 * 8 + 4);
        u32 p = rel_rva;
        while (rel_rva && p + 8u <= rel_rva + rel_sz && p + 8u <= img_size) {
            u32 page_rva = pe_u32(mem + p);
            u32 blk_sz   = pe_u32(mem + p + 4);
            if (blk_sz < 8u) break;
            u32 cnt = (blk_sz - 8u) / 2u;
            for (u32 k = 0; k < cnt; k++) {
                u16 e = pe_u16(mem + p + 8u + k * 2u);
                if ((e >> 12) == 10u) { /* IMAGE_REL_BASED_DIR64 */
                    u32 off = page_rva + (e & 0xFFFu);
                    if (off + 8u <= img_size) {
                        u64 *patch = (u64 *)(mem + off);
                        *patch = (u64)((long long)(*patch) + delta);
                    }
                }
            }
            p += blk_sz;
        }
    }

    /* Разрешаем импорты IAT (dir 1: kernel32.dll / msvcrt.dll) */
    if (ndir > 1) {
        u32 imp_rva = pe_u32(opt + 112 + 1 * 8);
        u32 p = imp_rva;
        while (imp_rva && p + 20u <= img_size) {
            u32 ilt_rva  = pe_u32(mem + p + 0);
            u32 name_rva = pe_u32(mem + p + 12);
            u32 iat_rva  = pe_u32(mem + p + 16);
            if (!name_rva && !iat_rva) break;
            const char *dll = (name_rva < img_size) ? (const char *)(mem + name_rva) : "";
            u32 tr = ilt_rva ? ilt_rva : iat_rva;
            for (u32 k = 0; tr + k * 8u + 8u <= img_size && iat_rva + k * 8u + 8u <= img_size; k++) {
                u64 ent = pe_u64(mem + tr + k * 8u);
                if (!ent) break;
                if (ent & (1ULL << 63)) continue; /* ordinal */
                u32 hn_rva = (u32)(ent & 0x7FFFFFFFu);
                if (hn_rva + 2u >= img_size) continue;
                const char *fn = (const char *)(mem + hn_rva + 2u);
                void *sym = pe_resolve_import(dll, fn);
                if (!sym) {
                    kfree_aligned(mem);
                    elf_scpy(err, err_cap, "unresolved Win32 import: ");
                    int ep = 0; while (err[ep]) ep++;
                    for (int c = 0; fn[c] && ep < err_cap - 1; c++) err[ep++] = fn[c];
                    err[ep] = 0;
                    return -4;
                }
                *(u64 *)(mem + iat_rva + k * 8u) = (u64)(uintptr_t)sym;
            }
            p += 20u;
        }
    }

    ELF_PROTECT_EXEC(mem, img_size);
    typedef int (WIN64_API *pe_entry_fn)(void);
    pe_entry_fn entry = (pe_entry_fn)(mem + entry_rva);

    int rc = 0;
#ifndef RING3_NO_HW
    guard_is_exit = 0; guard_exit_code = 0; guard_vec = 0;
    guard_active = 1;
    if (guard_save() == 0) {
        rc = entry();
        guard_active = 0;
    } else {
        guard_active = 0;
        if (guard_is_exit) rc = guard_exit_code;
        else { elf_scpy(err, err_cap, "PE32+ fault caught & isolated"); rc = -100 - (int)guard_vec; }
    }
#else
    rc = entry();
#endif
    kfree_aligned(mem);
    return rc;
}

#endif
