/* elf.h - загрузчик стандартных 64-битных ELF64 (ET_EXEC и релоцируемых ET_DYN с R_X86_64_RELATIVE).
 * Загружает нативные C/C++ приложения в динамическую кучу kheap (верхняя ОЗУ > 16 МБ). */
#ifndef ELF_H
#define ELF_H

#include "cravg_abi.h"

#define ELF_MAX_MODS 16

/* Стандартные константы ELF64 */
#define EI_NIDENT     16
#define ELFCLASS64    2
#define ELFDATA2LSB   1
#define ET_EXEC       2
#define ET_DYN        3
#define EM_X86_64     62
#define PT_LOAD       1
#define PT_DYNAMIC    2
#define DT_NULL       0
#define DT_RELA       7
#define DT_RELASZ     8
#define DT_RELAENT    9
#define R_X86_64_RELATIVE 8u

struct elf64_ehdr {
    u8  e_ident[EI_NIDENT];
    u16 e_type;
    u16 e_machine;
    u32 e_version;
    u64 e_entry;
    u64 e_phoff;
    u64 e_shoff;
    u32 e_flags;
    u16 e_ehsize;
    u16 e_phentsize;
    u16 e_phnum;
    u16 e_shentsize;
    u16 e_shnum;
    u16 e_shstrndx;
};

struct elf64_phdr {
    u32 p_type;
    u32 p_flags;
    u64 p_offset;
    u64 p_vaddr;
    u64 p_paddr;
    u64 p_filesz;
    u64 p_memsz;
    u64 p_align;
};

struct elf64_dyn {
    long long d_tag;
    u64 d_val;
};

struct elf64_rela {
    u64 r_offset;
    u64 r_info;
    long long r_addend;
};

struct elf_mod {
    int active;
    int is_wm;
    void *mem_base;
    u64 mem_size;
    cravg_entry_fn entry;
    char path[64];
    struct cravg_app_desc desc;
};

#ifndef XBSS
#define XBSS
#endif
static struct elf_mod elf_mods[ELF_MAX_MODS] XBSS;

#ifndef ELF_PROTECT_EXEC
#define ELF_PROTECT_EXEC(ptr, sz) do { (void)(ptr); (void)(sz); } while (0)
#endif

static void elf_scpy(char *d, int cap, const char *s) {
    int i = 0;
    if (!d || cap <= 0) return;
    if (s) while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static int elf_load_buf(const u8 *data, u32 len, const char *name, char *err, int err_cap) {
    if (!data || len < sizeof(struct elf64_ehdr)) { elf_scpy(err, err_cap, "file too small for ELF64"); return -1; }
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)data;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') {
        elf_scpy(err, err_cap, "not an ELF binary"); return -2;
    }
    if (eh->e_ident[4] != ELFCLASS64 || eh->e_ident[5] != ELFDATA2LSB || eh->e_machine != EM_X86_64) {
        elf_scpy(err, err_cap, "unsupported ELF arch (need x86_64 LE)"); return -3;
    }
    if (eh->e_type != ET_DYN && eh->e_type != ET_EXEC) {
        elf_scpy(err, err_cap, "unsupported ELF type (need ET_DYN or ET_EXEC)"); return -4;
    }
    if (eh->e_phnum == 0 || eh->e_phentsize < sizeof(struct elf64_phdr) ||
        eh->e_phoff + (u64)eh->e_phnum * eh->e_phentsize > (u64)len) {
        elf_scpy(err, err_cap, "corrupt ELF program headers"); return -5;
    }

    int slot = -1;
    for (int i = 0; i < ELF_MAX_MODS; i++) if (!elf_mods[i].active) { slot = i; break; }
    if (slot < 0) { elf_scpy(err, err_cap, "too many loaded native modules"); return -6; }

    u64 min_va = ~(u64)0, max_va = 0;
    int nload = 0;
    const struct elf64_phdr *dyn_ph = 0;
    for (u16 i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(data + eh->e_phoff + (u64)i * eh->e_phentsize);
        if (ph->p_type == PT_DYNAMIC) dyn_ph = ph;
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        if (ph->p_filesz > ph->p_memsz || ph->p_offset + ph->p_filesz > (u64)len) {
            elf_scpy(err, err_cap, "invalid PT_LOAD segment bounds"); return -7;
        }
        if (ph->p_vaddr < min_va) min_va = ph->p_vaddr;
        if (ph->p_vaddr + ph->p_memsz > max_va) max_va = ph->p_vaddr + ph->p_memsz;
        nload++;
    }
    if (!nload || max_va <= min_va || (max_va - min_va) > (64u * 1024u * 1024u)) {
        elf_scpy(err, err_cap, "no valid PT_LOAD segments"); return -8;
    }

    u64 span = max_va - min_va;
    void *mem = 0;
    uintptr_t bias = 0;
    if (eh->e_type == ET_DYN) {
        mem = kmalloc_aligned(span, 4096u);
        if (!mem) { elf_scpy(err, err_cap, "out of native heap memory"); return -9; }
        bias = (uintptr_t)mem - (uintptr_t)min_va;
    } else {
        /* ET_EXEC: допускаем только адреса >= 16 МБ */
        if (min_va < 0x1000000u) { elf_scpy(err, err_cap, "ET_EXEC load address below 16 MiB"); return -10; }
        mem = (void *)(uintptr_t)min_va;
        bias = 0;
    }

    u8 *dst_all = (u8 *)(bias + (uintptr_t)min_va);
    for (u64 i = 0; i < span; i++) dst_all[i] = 0;

    for (u16 i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(data + eh->e_phoff + (u64)i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD || ph->p_filesz == 0) continue;
        u8 *dst = (u8 *)(bias + (uintptr_t)ph->p_vaddr);
        const u8 *src = data + ph->p_offset;
        for (u64 k = 0; k < ph->p_filesz; k++) dst[k] = src[k];
    }

    /* Обрабатываем R_X86_64_RELATIVE из PT_DYNAMIC (для ET_DYN) */
    if (eh->e_type == ET_DYN && dyn_ph && dyn_ph->p_memsz >= sizeof(struct elf64_dyn)) {
        const struct elf64_dyn *dyn = (const struct elf64_dyn *)(bias + (uintptr_t)dyn_ph->p_vaddr);
        u64 rela_va = 0, rela_sz = 0, rela_ent = sizeof(struct elf64_rela);
        u64 max_d = dyn_ph->p_memsz / sizeof(struct elf64_dyn);
        for (u64 i = 0; i < max_d && dyn[i].d_tag != DT_NULL; i++) {
            if (dyn[i].d_tag == DT_RELA) rela_va = dyn[i].d_val;
            else if (dyn[i].d_tag == DT_RELASZ) rela_sz = dyn[i].d_val;
            else if (dyn[i].d_tag == DT_RELAENT && dyn[i].d_val) rela_ent = dyn[i].d_val;
        }
        if (rela_va && rela_sz && rela_ent >= sizeof(struct elf64_rela)) {
            u64 cnt = rela_sz / rela_ent;
            for (u64 i = 0; i < cnt; i++) {
                const struct elf64_rela *r = (const struct elf64_rela *)(bias + (uintptr_t)rela_va + (uintptr_t)(i * rela_ent));
                u32 rtype = (u32)(r->r_info & 0xFFFFFFFFu);
                if (rtype == R_X86_64_RELATIVE) {
                    if (r->r_offset >= min_va && r->r_offset + 8u <= max_va) {
                        u64 *patch = (u64 *)(bias + (uintptr_t)r->r_offset);
                        *patch = (u64)((uintptr_t)bias + (uintptr_t)r->r_addend);
                    }
                }
            }
        }
    }

    ELF_PROTECT_EXEC(dst_all, span);

    struct elf_mod *m = &elf_mods[slot];
    for (unsigned i = 0; i < sizeof(*m); i++) ((u8 *)m)[i] = 0;
    m->active = 1;
    m->is_wm = 0;
    m->mem_base = (eh->e_type == ET_DYN) ? mem : 0;
    m->mem_size = span;
    m->entry = (cravg_entry_fn)(bias + (uintptr_t)eh->e_entry);
    elf_scpy(m->path, (int)sizeof m->path, name ? name : "app.elf");
    return slot;
}

static void elf_unload(int id) {
    if (id < 0 || id >= ELF_MAX_MODS || !elf_mods[id].active) return;
    struct elf_mod *m = &elf_mods[id];
    if (m->is_wm && m->desc.on_close) m->desc.on_close(m->desc.state);
    if (m->mem_base) kfree_aligned(m->mem_base);
    m->active = 0; m->is_wm = 0; m->mem_base = 0; m->mem_size = 0; m->entry = 0;
}

static int elf_load_path(const char *path, char *err, int err_cap) {
    if (!path || !path[0]) { elf_scpy(err, err_cap, "empty path"); return -1; }
    u32 sz = 0;
    u8 *buf = iso_read_alloc(path, &sz);
    if (buf) {
        int id = elf_load_buf(buf, sz, path, err, err_cap);
        kfree(buf);
        return id;
    }
    /* Резерв: чтение небольшого ELF из RAMFS */
    int fi = fs_resolve(path);
    if (fi >= 0 && !fsn[fi].dir && fsn[fi].size > 0) {
        return elf_load_buf(fsdata[fi], (u32)fsn[fi].size, path, err, err_cap);
    }
    elf_scpy(err, err_cap, "file not found on ISO9660 or RAMFS");
    return -1;
}

static int elf_run_cli(const char *path, const char *args, const struct cravg_api *api, char *err, int err_cap) {
    int id = elf_load_path(path, err, err_cap);
    if (id < 0) return id;
    int rc = 0;
#ifdef ELF_CRASH_GUARD
    guard_is_exit = 0; guard_vec = 0; guard_active = 1;
    if (guard_save() == 0) {
        rc = elf_mods[id].entry(api, CRAVG_MODE_CLI, args ? args : "", 0);
        guard_active = 0;
    } else {
        guard_active = 0;
        elf_scpy(err, err_cap, "native app crashed (fault isolated)");
        rc = -100 - (int)guard_vec;
    }
#else
    rc = elf_mods[id].entry(api, CRAVG_MODE_CLI, args ? args : "", 0);
#endif
    elf_unload(id);
    return rc;
}

static int elf_open_wm(const char *path, const char *args, const struct cravg_api *api, char *err, int err_cap) {
    int id = elf_load_path(path, err, err_cap);
    if (id < 0) return id;
    struct elf_mod *m = &elf_mods[id];
    int rc = 0;
#ifdef ELF_CRASH_GUARD
    guard_is_exit = 0; guard_vec = 0; guard_active = 1;
    if (guard_save() == 0) {
        rc = m->entry(api, CRAVG_MODE_WM, args ? args : "", &m->desc);
        guard_active = 0;
    } else {
        guard_active = 0;
        m->desc.on_close = 0;
        elf_unload(id);
        elf_scpy(err, err_cap, "native app crashed during init (isolated)");
        return -1;
    }
#else
    rc = m->entry(api, CRAVG_MODE_WM, args ? args : "", &m->desc);
#endif
    if (rc != 0 || !m->desc.on_draw) {
        elf_unload(id);
        elf_scpy(err, err_cap, rc ? "app failed to open WM window" : "app has no WM on_draw");
        return -1;
    }
    m->is_wm = 1;
    return id;
}

static int elf_active_count(void) {
    int n = 0;
    for (int i = 0; i < ELF_MAX_MODS; i++) if (elf_mods[i].active) n++;
    return n;
}

#endif
