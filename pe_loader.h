/* pe_loader.h - Загрузчик Windows PE32+ (.exe x86_64) и мини-Wine слой совместимости CravgOS 0.17.0.
 * Парсит MZ/PE32+, мапит секции в kheap, применяет .reloc (DIR64), связывает IAT с:
 *  - kernel32.dll (консоль, файлы RAMFS/ISO, куча, VirtualAlloc/Free, QPC, CriticalSection, GetTickCount)
 *  - msvcrt.dll   (puts, putchar, malloc, free, strlen, memcpy, memset, exit)
 *  - ws2_32.dll   (WSAStartup/Cleanup, UDP socket/bind/sendto/recvfrom/closesocket + loopback)
 */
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

/* Таблица открытых Win32 файлов и сокетов на время выполнения .exe */
#define W32_MAX_H 16
struct w32_file {
    int used, is_iso, fs_idx;
    u32 off, iso_lba, iso_size;
};
struct w32_sock {
    int used, bound;
    u16 lport;
    u32 rx_head, rx_tail, rx_cnt;
    u32 rx_ip[8];
    u16 rx_port[8];
    u16 rx_len[8];
    u8  rx_data[8][512];
};
static struct w32_file *w32_files;
static struct w32_sock *w32_socks;
static u16 w32_next_port = 45000u;

static void w32_rt_init(void) {
    w32_files = (struct w32_file *)kcalloc(W32_MAX_H, sizeof(struct w32_file));
    w32_socks = (struct w32_sock *)kcalloc(8, sizeof(struct w32_sock));
}
static void w32_rt_free(void) {
    if (w32_files) { kfree(w32_files); w32_files = 0; }
    if (w32_socks) { kfree(w32_socks); w32_socks = 0; }
}

/* ---------- Win64 MS ABI shims (kernel32.dll + msvcrt.dll + ws2_32.dll) ---------- */
#define WIN64_API __attribute__((ms_abi))

static u64 WIN64_API w32_GetStdHandle(u32 nStdHandle) {
    if (nStdHandle == (u32)-11) return 1;
    if (nStdHandle == (u32)-12) return 2;
    if (nStdHandle == (u32)-10) return 0;
    return (u64)-1;
}

static u64 WIN64_API w32_CreateFileA(const char *name, u32 access, u32 share, void *sa, u32 disp, u32 flags, u64 tmpl) {
    (void)access; (void)share; (void)sa; (void)flags; (void)tmpl;
    if (!name || !w32_files) return (u64)-1;
    int slot = -1;
    for (int i = 0; i < W32_MAX_H; i++) if (!w32_files[i].used) { slot = i; break; }
    if (slot < 0) return (u64)-1;
    int fi = fs_resolve(name);
    if (fi < 0 && (disp == 1 || disp == 2 || disp == 4)) fi = fs_create(name, 0);
    if (fi >= 0 && !fsn[fi].dir) {
        w32_files[slot].used = 1; w32_files[slot].is_iso = 0;
        w32_files[slot].fs_idx = fi; w32_files[slot].off = 0;
        return (u64)(0x100 + slot);
    }
    u32 lba = 0, sz = 0; int isd = 0;
    if (iso_present && iso_stat(name, &lba, &sz, &isd) == 0 && !isd) {
        w32_files[slot].used = 1; w32_files[slot].is_iso = 1;
        w32_files[slot].iso_lba = lba; w32_files[slot].iso_size = sz; w32_files[slot].off = 0;
        return (u64)(0x100 + slot);
    }
    return (u64)-1;
}

static int WIN64_API w32_ReadFile(u64 hFile, void *buf, u32 nBytes, u32 *nRead, void *ov) {
    (void)ov;
    if (nRead) *nRead = 0;
    if (!buf || !w32_files || hFile < 0x100 || hFile >= 0x100 + W32_MAX_H) return 0;
    struct w32_file *f = &w32_files[hFile - 0x100];
    if (!f->used) return 0;
    if (!f->is_iso) {
        u32 rem = fsn[f->fs_idx].size > f->off ? (fsn[f->fs_idx].size - f->off) : 0;
        u32 n = nBytes < rem ? nBytes : rem;
        for (u32 i = 0; i < n; i++) ((u8 *)buf)[i] = fsdata[f->fs_idx][f->off + i];
        f->off += n;
        if (nRead) *nRead = n;
        return 1;
    }
    int got = r3_iso_read_at(f->iso_lba, f->iso_size, f->off, (u8 *)buf, nBytes);
    if (got < 0) return 0;
    f->off += (u32)got;
    if (nRead) *nRead = (u32)got;
    return 1;
}

static int WIN64_API w32_WriteFile(u64 hFile, const void *buf, u32 nBytes, u32 *nWritten, void *overlapped) {
    (void)overlapped;
    if ((hFile == 1 || hFile == 2) && buf) {
        const char *s = (const char *)buf;
        for (u32 i = 0; i < nBytes; i++) putc(s[i]);
        if (nWritten) *nWritten = nBytes;
        return 1;
    }
    if (buf && w32_files && hFile >= 0x100 && hFile < 0x100 + W32_MAX_H) {
        struct w32_file *f = &w32_files[hFile - 0x100];
        if (f->used && !f->is_iso) {
            int w = fs_write(f->fs_idx, (const char *)buf, (int)nBytes, 1);
            if (w >= 0) { f->off = fsn[f->fs_idx].size; if (nWritten) *nWritten = (u32)w; return 1; }
        }
    }
    if (nWritten) *nWritten = 0;
    return 0;
}

static int WIN64_API w32_CloseHandle(u64 h) {
    if (w32_files && h >= 0x100 && h < 0x100 + W32_MAX_H) { w32_files[h - 0x100].used = 0; return 1; }
    return 1;
}
static u32 WIN64_API w32_GetFileSize(u64 h, u32 *hi) {
    if (hi) *hi = 0;
    if (!w32_files || h < 0x100 || h >= 0x100 + W32_MAX_H) return (u32)-1;
    struct w32_file *f = &w32_files[h - 0x100];
    if (!f->used) return (u32)-1;
    return f->is_iso ? f->iso_size : fsn[f->fs_idx].size;
}
static u32 WIN64_API w32_SetFilePointer(u64 h, int dist, int *hi, u32 method) {
    (void)hi;
    if (!w32_files || h < 0x100 || h >= 0x100 + W32_MAX_H) return (u32)-1;
    struct w32_file *f = &w32_files[h - 0x100];
    if (!f->used) return (u32)-1;
    u32 sz = f->is_iso ? f->iso_size : fsn[f->fs_idx].size;
    long long np = (method == 0) ? dist : (method == 1) ? ((long long)f->off + dist) : ((long long)sz + dist);
    if (np < 0) np = 0;
    f->off = (u32)np;
    return f->off;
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
static int WIN64_API w32_QueryPerformanceCounter(u64 *out) { if (out) *out = now_us(); return 1; }
static int WIN64_API w32_QueryPerformanceFrequency(u64 *out) { if (out) *out = 1000000ULL; return 1; }
static void WIN64_API w32_Sleep(u32 ms) { delay_ms(ms); }
static u64 WIN64_API w32_GetProcessHeap(void) { return 0xCAFE0001ULL; }
static void *WIN64_API w32_HeapAlloc(u64 h, u32 flags, u64 sz) {
    (void)h;
    return (flags & 8u) ? kcalloc(1, sz) : kmalloc(sz);
}
static int WIN64_API w32_HeapFree(u64 h, u32 flags, void *p) { (void)h; (void)flags; kfree(p); return 1; }
static void *WIN64_API w32_VirtualAlloc(void *addr, u64 sz, u32 atype, u32 prot) {
    (void)addr; (void)atype; (void)prot;
    return sz ? kcalloc(1, (sz + 4095ULL) & ~4095ULL) : 0;
}
static int WIN64_API w32_VirtualFree(void *addr, u64 sz, u32 ftype) { (void)sz; (void)ftype; kfree(addr); return 1; }
static void WIN64_API w32_NoOpCS(void *cs) { (void)cs; }
static u32 WIN64_API w32_GetCurrentProcessId(void) { return 200; }
static u32 WIN64_API w32_GetCurrentThreadId(void) { return 201; }
static const char *WIN64_API w32_GetCommandLineA(void) { return "win_app.exe"; }
static int WIN64_API w32_puts(const char *s) { if (s) { puts(s); putc('\n'); } return 0; }
static int WIN64_API w32_putchar(int c) { putc((char)c); return c; }
static void *WIN64_API w32_malloc(u64 sz) { return kmalloc(sz); }
static void WIN64_API w32_free(void *p) { kfree(p); }
static u64 WIN64_API w32_strlen(const char *s) { u64 n = 0; if (s) while (s[n]) n++; return n; }
static void *WIN64_API w32_memcpy(void *d, const void *s, u64 n) {
    for (u64 i = 0; i < n; i++) ((u8 *)d)[i] = ((const u8 *)s)[i];
    return d;
}
static void *WIN64_API w32_memset(void *d, int v, u64 n) {
    for (u64 i = 0; i < n; i++) ((u8 *)d)[i] = (u8)v;
    return d;
}

/* WinSock2 (ws2_32.dll) базовый UDP + loopback слой */
static int WIN64_API w32_WSAStartup(u16 ver, void *data) { (void)ver; (void)data; return 0; }
static int WIN64_API w32_WSACleanup(void) { return 0; }
static u16 WIN64_API w32_htons(u16 v) { return (u16)((v << 8) | (v >> 8)); }
static u32 WIN64_API w32_htonl(u32 v) { return ((v & 0xFFu) << 24) | ((v & 0xFF00u) << 8) | ((v >> 8) & 0xFF00u) | (v >> 24); }
static u64 WIN64_API w32_socket(int af, int st, int proto) {
    (void)proto;
    if (af != 2 || st != 2 || !w32_socks) return (u64)-1;
    for (int i = 0; i < 8; i++) if (!w32_socks[i].used) { w32_socks[i].used = 1; w32_socks[i].bound = 0; w32_socks[i].rx_cnt = 0; return (u64)(0x200 + i); }
    return (u64)-1;
}
static int WIN64_API w32_bind(u64 s, const u8 *sa, int len) {
    if (!w32_socks || s < 0x200 || s >= 0x208 || !sa || len < 16) return -1;
    struct w32_sock *sk = &w32_socks[s - 0x200];
    u16 pt = (u16)((sa[2] << 8) | sa[3]);
    sk->lport = pt ? pt : (w32_next_port++);
    sk->bound = 1;
    return 0;
}
static int WIN64_API w32_sendto(u64 s, const u8 *buf, int len, int fl, const u8 *sa, int salen) {
    (void)fl;
    if (!w32_socks || s < 0x200 || s >= 0x208 || !buf || !sa || salen < 16 || len < 0) return -1;
    struct w32_sock *sk = &w32_socks[s - 0x200];
    if (!sk->bound) { sk->lport = w32_next_port++; sk->bound = 1; }
    u16 dp = (u16)((sa[2] << 8) | sa[3]);
    u32 dip = ((u32)sa[4] << 24) | ((u32)sa[5] << 16) | ((u32)sa[6] << 8) | sa[7];
    int cp = len > 512 ? 512 : len;
    if ((dip >> 24) == 127u) {
        for (int i = 0; i < 8; i++) {
            struct w32_sock *dst = &w32_socks[i];
            if (dst->used && dst->bound && dst->lport == dp && dst->rx_cnt < 8) {
                u32 t = dst->rx_tail;
                dst->rx_ip[t] = 0x7F000001u; dst->rx_port[t] = sk->lport; dst->rx_len[t] = (u16)cp;
                for (int k = 0; k < cp; k++) dst->rx_data[t][k] = buf[k];
                dst->rx_tail = (t + 1u) & 7u; dst->rx_cnt++;
                return cp;
            }
        }
        return cp;
    }
#ifdef NET_H
    const u8 *mac = net_mac_for(dip);
    if (!mac) return -1;
    return udp_send(mac, nip, dip, sk->lport, dp, buf, cp) >= 0 ? cp : -1;
#else
    return -1;
#endif
}
static int WIN64_API w32_recvfrom(u64 s, u8 *buf, int len, int fl, u8 *sa, int *salen) {
    (void)fl;
    if (!w32_socks || s < 0x200 || s >= 0x208 || !buf || len <= 0) return -1;
    struct w32_sock *sk = &w32_socks[s - 0x200];
    if (sk->rx_cnt == 0) return -1;
    u32 h = sk->rx_head;
    int cp = sk->rx_len[h] < len ? sk->rx_len[h] : len;
    for (int k = 0; k < cp; k++) buf[k] = sk->rx_data[h][k];
    if (sa && salen && *salen >= 16) {
        for (int i = 0; i < 16; i++) sa[i] = 0;
        sa[0] = 2; sa[2] = (u8)(sk->rx_port[h] >> 8); sa[3] = (u8)(sk->rx_port[h] & 0xFF);
        sa[4] = (u8)(sk->rx_ip[h] >> 24); sa[5] = (u8)(sk->rx_ip[h] >> 16);
        sa[6] = (u8)(sk->rx_ip[h] >> 8);  sa[7] = (u8)(sk->rx_ip[h] & 0xFF);
        *salen = 16;
    }
    sk->rx_head = (h + 1u) & 7u; sk->rx_cnt--;
    return cp;
}
static int WIN64_API w32_closesocket(u64 s) {
    if (w32_socks && s >= 0x200 && s < 0x208) { w32_socks[s - 0x200].used = 0; return 0; }
    return -1;
}

static void *pe_resolve_import(const char *dll, const char *fn) {
    (void)dll;
    if (pe_ieq(fn, "GetStdHandle"))              return (void *)w32_GetStdHandle;
    if (pe_ieq(fn, "CreateFileA"))               return (void *)w32_CreateFileA;
    if (pe_ieq(fn, "ReadFile"))                  return (void *)w32_ReadFile;
    if (pe_ieq(fn, "WriteFile"))                 return (void *)w32_WriteFile;
    if (pe_ieq(fn, "CloseHandle"))               return (void *)w32_CloseHandle;
    if (pe_ieq(fn, "GetFileSize"))               return (void *)w32_GetFileSize;
    if (pe_ieq(fn, "SetFilePointer"))            return (void *)w32_SetFilePointer;
    if (pe_ieq(fn, "WriteConsoleA"))             return (void *)w32_WriteConsoleA;
    if (pe_ieq(fn, "ExitProcess"))               return (void *)w32_ExitProcess;
    if (pe_ieq(fn, "GetTickCount"))              return (void *)w32_GetTickCount;
    if (pe_ieq(fn, "GetTickCount64"))            return (void *)w32_GetTickCount64;
    if (pe_ieq(fn, "QueryPerformanceCounter"))   return (void *)w32_QueryPerformanceCounter;
    if (pe_ieq(fn, "QueryPerformanceFrequency")) return (void *)w32_QueryPerformanceFrequency;
    if (pe_ieq(fn, "Sleep"))                     return (void *)w32_Sleep;
    if (pe_ieq(fn, "GetProcessHeap"))            return (void *)w32_GetProcessHeap;
    if (pe_ieq(fn, "HeapAlloc"))                 return (void *)w32_HeapAlloc;
    if (pe_ieq(fn, "HeapFree"))                  return (void *)w32_HeapFree;
    if (pe_ieq(fn, "VirtualAlloc"))              return (void *)w32_VirtualAlloc;
    if (pe_ieq(fn, "VirtualFree"))               return (void *)w32_VirtualFree;
    if (pe_ieq(fn, "InitializeCriticalSection") || pe_ieq(fn, "EnterCriticalSection") ||
        pe_ieq(fn, "LeaveCriticalSection") || pe_ieq(fn, "DeleteCriticalSection")) return (void *)w32_NoOpCS;
    if (pe_ieq(fn, "GetCurrentProcessId"))       return (void *)w32_GetCurrentProcessId;
    if (pe_ieq(fn, "GetCurrentThreadId"))        return (void *)w32_GetCurrentThreadId;
    if (pe_ieq(fn, "GetCommandLineA"))           return (void *)w32_GetCommandLineA;
    if (pe_ieq(fn, "puts"))                      return (void *)w32_puts;
    if (pe_ieq(fn, "putchar"))                   return (void *)w32_putchar;
    if (pe_ieq(fn, "malloc"))                    return (void *)w32_malloc;
    if (pe_ieq(fn, "free"))                      return (void *)w32_free;
    if (pe_ieq(fn, "strlen"))                    return (void *)w32_strlen;
    if (pe_ieq(fn, "memcpy"))                    return (void *)w32_memcpy;
    if (pe_ieq(fn, "memset"))                    return (void *)w32_memset;
    if (pe_ieq(fn, "exit") || pe_ieq(fn, "_exit")) return (void *)w32_ExitProcess;
    if (pe_ieq(fn, "WSAStartup"))                return (void *)w32_WSAStartup;
    if (pe_ieq(fn, "WSACleanup"))                return (void *)w32_WSACleanup;
    if (pe_ieq(fn, "htons") || pe_ieq(fn, "ntohs")) return (void *)w32_htons;
    if (pe_ieq(fn, "htonl") || pe_ieq(fn, "ntohl")) return (void *)w32_htonl;
    if (pe_ieq(fn, "socket"))                    return (void *)w32_socket;
    if (pe_ieq(fn, "bind"))                      return (void *)w32_bind;
    if (pe_ieq(fn, "sendto"))                    return (void *)w32_sendto;
    if (pe_ieq(fn, "recvfrom"))                  return (void *)w32_recvfrom;
    if (pe_ieq(fn, "closesocket"))               return (void *)w32_closesocket;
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
    if (img_size < 4096u || img_size > 32u * 1024u * 1024u || entry_rva >= img_size) {
        elf_scpy(err, err_cap, "invalid PE32+ image size/entry"); return -2;
    }

    u8 *mem = (u8 *)kmalloc_aligned(img_size, 4096u);
    if (!mem) { elf_scpy(err, err_cap, "out of kheap memory for PE32+"); return -3; }
    for (u32 i = 0; i < img_size; i++) mem[i] = 0;
    u32 hc = hdr_size < len ? hdr_size : len;
    if (hc > img_size) hc = img_size;
    for (u32 i = 0; i < hc; i++) mem[i] = data[i];

    u32 sec_off = pe_off + 24u + (u32)opt_sz;
    for (u16 i = 0; i < nsec; i++) {
        if (sec_off + (u32)(i + 1) * 40u > len) break;
        const u8 *sh = data + sec_off + (u32)i * 40u;
        u32 va = pe_u32(sh + 12), rsz = pe_u32(sh + 16), roff = pe_u32(sh + 20);
        if (rsz > 0 && roff + rsz <= len && va + rsz <= img_size) {
            for (u32 k = 0; k < rsz; k++) mem[va + k] = data[roff + k];
        }
    }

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
                if ((e >> 12) == 10u) {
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
                if (ent & (1ULL << 63)) continue;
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

    w32_rt_init();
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
    w32_rt_free();
    kfree_aligned(mem);
    return rc;
}

#endif
