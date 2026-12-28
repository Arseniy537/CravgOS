#!/usr/bin/env python3
"""tools/mkso.py - Собирает Linux x86_64 ELF64 shared library (.so) или динамически слинкованный ELF64
с реальными DT_NEEDED, DT_SYMTAB, DT_STRTAB, DT_HASH и DT_RELA (R_X86_64_RELATIVE + R_X86_64_GLOB_DAT)."""
import struct, sys, subprocess, re

SKIP_PE_SECS = {'.reloc', '.edata', '.idata', '.pdata', '.xdata', '.rsrc', '.debug'}

def parse_pe(data: bytes):
    pe_off = struct.unpack_from('<I', data, 0x3C)[0]
    assert data[pe_off:pe_off+4] == b'PE\0\0', "Invalid PE"
    machine, nsec = struct.unpack_from('<HH', data, pe_off + 4)
    assert machine == 0x8664, f"Expected x86_64 PE, got {hex(machine)}"
    opt_sz = struct.unpack_from('<H', data, pe_off + 20)[0]
    opt_off = pe_off + 24
    assert struct.unpack_from('<H', data, opt_off)[0] == 0x20B, "Expected PE32+"
    entry_rva = struct.unpack_from('<I', data, opt_off + 16)[0]
    image_base = struct.unpack_from('<Q', data, opt_off + 24)[0]
    n_rva = struct.unpack_from('<I', data, opt_off + 108)[0]
    dd_off = opt_off + 112
    exp_rva, exp_sz = struct.unpack_from('<II', data, dd_off + 0 * 8) if n_rva > 0 else (0, 0)
    rel_rva, rel_sz = struct.unpack_from('<II', data, dd_off + 5 * 8) if n_rva > 5 else (0, 0)
    sec_off = opt_off + opt_sz
    secs = []
    reloc_raw = b''
    all_secs = []
    for i in range(nsec):
        o = sec_off + i * 40
        nm = data[o:o+8].split(b'\0', 1)[0].decode('ascii', errors='ignore')
        vsize, vaddr, rsize, rptr = struct.unpack_from('<IIII', data, o + 8)
        chars = struct.unpack_from('<I', data, o + 36)[0]
        all_secs.append((nm, vaddr, max(vsize, rsize), rsize, rptr, chars))
        if nm == '.reloc' or (rel_rva and vaddr == rel_rva):
            reloc_raw = data[rptr:rptr + (rel_sz if rel_sz else min(vsize, rsize))]
            continue
        if any(nm.startswith(p) for p in SKIP_PE_SECS) or (chars & 0x02000000):
            continue
        secs.append((nm, vaddr, max(vsize, rsize), rsize, rptr, chars))
    return entry_rva, image_base, exp_rva, exp_sz, reloc_raw, secs, all_secs

def rva_to_off(all_secs, rva):
    for _, va, vsz, rsz, rptr, _ in all_secs:
        if va <= rva < va + max(vsz, rsz):
            return rptr + (rva - va)
    return None

def read_cstr(data, off):
    end = data.index(b'\0', off)
    return data[off:end].decode('ascii', errors='ignore')

def extract_pe_exports(data, all_secs, exp_rva):
    if not exp_rva:
        return []
    eo = rva_to_off(all_secs, exp_rva)
    if eo is None:
        return []
    n_funcs, n_names, addr_rva, name_rva, ord_rva = struct.unpack_from('<IIIII', data, eo + 20)
    ao = rva_to_off(all_secs, addr_rva)
    no = rva_to_off(all_secs, name_rva)
    oo = rva_to_off(all_secs, ord_rva)
    exports = []
    for i in range(n_names):
        nrva = struct.unpack_from('<I', data, no + i * 4)[0]
        ordi = struct.unpack_from('<H', data, oo + i * 2)[0]
        frva = struct.unpack_from('<I', data, ao + ordi * 4)[0]
        nm = read_cstr(data, rva_to_off(all_secs, nrva))
        exports.append((nm, frva))
    return exports

def build_elf_dyn(data: bytes, exports=None, needed=None, glob_imports=None) -> bytes:
    exports = exports or []
    needed = needed or []
    glob_imports = glob_imports or []  # list of (sym_name, slot_rva)
    entry_rva, image_base, exp_rva, _, reloc_raw, secs, all_secs = parse_pe(data)
    if not exports and exp_rva:
        exports = extract_pe_exports(data, all_secs, exp_rva)

    min_rva = min(s[1] for s in secs)
    max_mem = max(s[1] + s[2] for s in secs)
    img_sz = (max_mem - min_rva + 15) & ~15
    img = bytearray(img_sz)
    for _, va, vsz, rsz, rptr, chars in secs:
        if rsz > 0 and rptr > 0 and (chars & 0x80) == 0:
            n = min(vsz, rsz)
            img[va - min_rva:va - min_rva + n] = data[rptr:rptr + n]

    # PE base relocations -> R_X86_64_RELATIVE (type 8)
    relas = []
    pos = 0
    while pos + 8 <= len(reloc_raw):
        prva, bsz = struct.unpack_from('<II', reloc_raw, pos)
        if bsz < 8 or pos + bsz > len(reloc_raw):
            break
        for k in range((bsz - 8) // 2):
            ent = struct.unpack_from('<H', reloc_raw, pos + 8 + k * 2)[0]
            if (ent >> 12) == 10:
                rva = prva + (ent & 0xFFF)
                if min_rva <= rva <= max_mem - 8:
                    cur = struct.unpack_from('<Q', img, rva - min_rva)[0]
                    relas.append((rva, 8, cur - image_base))
        pos += bsz

    # Classify section executability for STT_FUNC vs STT_OBJECT
    def is_code_rva(rva):
        for _, va, vsz, rsz, _, chars in all_secs:
            if va <= rva < va + max(vsz, rsz):
                return bool(chars & 0x20000020)  # IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_CNT_CODE
        return True

    def elf_hash(name: str) -> int:
        h = 0
        for b in name.encode('ascii'):
            h = ((h << 4) + b) & 0xFFFFFFFF
            g = h & 0xF0000000
            if g:
                h ^= g >> 24
            h &= ~g & 0xFFFFFFFF
        return h

    # Build .dynstr and .dynsym (symbol 0 = STN_UNDEF)
    strtab = bytearray(b'\0')
    def add_str(s: str) -> int:
        off = len(strtab)
        strtab.extend(s.encode('ascii') + b'\0')
        return off

    syms = [struct.pack('<IBBHQQ', 0, 0, 0, 0, 0, 0)]  # index 0
    exp_indices = []
    for nm, frva in exports:
        idx = len(syms)
        st_info = 0x12 if is_code_rva(frva) else 0x11  # STB_GLOBAL | (STT_FUNC or STT_OBJECT)
        st_size = 0 if is_code_rva(frva) else 8
        syms.append(struct.pack('<IBBHQQ', add_str(nm), st_info, 0, 1, frva, st_size))
        exp_indices.append((nm, idx))
    for nm, slot_rva in glob_imports:
        idx = len(syms)
        syms.append(struct.pack('<IBBHQQ', add_str(nm), 0x12, 0, 0, 0, 0))
        # R_X86_64_GLOB_DAT = 6
        relas.append((slot_rva, (idx << 32) | 6, 0))

    needed_offs = [add_str(lib) for lib in needed]
    sym_bytes = b''.join(syms)
    while len(strtab) & 7:
        strtab.append(0)

    # Real SysV DT_HASH table for O(1) symbol lookup in ring3.h
    nchain = len(syms)
    nbucket = 257 if len(exp_indices) > 32 else max(1, len(exp_indices) | 1)
    buckets = [0] * nbucket
    chains = [0] * nchain
    for nm, idx in exp_indices:
        b = elf_hash(nm) % nbucket
        chains[idx] = buckets[b]
        buckets[b] = idx
    hash_bytes = (struct.pack('<II', nbucket, nchain)
                  + struct.pack(f'<{nbucket}I', *buckets)
                  + struct.pack(f'<{nchain}I', *chains))
    while len(hash_bytes) & 7:
        hash_bytes += b'\0'

    rela_bytes = bytearray()
    for roff, rinfo, radd in relas:
        rela_bytes += struct.pack('<QQq', roff, rinfo, radd)

    sym_rva = min_rva + len(img)
    str_rva = sym_rva + len(sym_bytes)
    hash_rva = str_rva + len(strtab)
    rela_rva = hash_rva + len(hash_bytes)
    dyn_rva = rela_rva + len(rela_bytes)

    dyn_entries = []
    for noff in needed_offs:
        dyn_entries.append((1, noff))             # DT_NEEDED
    dyn_entries += [
        (4, hash_rva),                            # DT_HASH
        (5, str_rva),                             # DT_STRTAB
        (6, sym_rva),                             # DT_SYMTAB
        (10, len(strtab)),                        # DT_STRSZ
        (11, 24),                                 # DT_SYMENT
        (7, rela_rva),                            # DT_RELA
        (8, len(rela_bytes)),                     # DT_RELASZ
        (9, 24),                                  # DT_RELAENT
        (0, 0),                                   # DT_NULL
    ]
    dyn_bytes = b''.join(struct.pack('<qQ', t, v) for t, v in dyn_entries)

    payload = bytes(img) + sym_bytes + bytes(strtab) + hash_bytes + bytes(rela_bytes) + dyn_bytes
    file_off = 0x1000
    ehdr = struct.pack(
        '<16sHHIQQQIHHHHHH',
        b'\x7fELF\x02\x01\x01' + b'\x00' * 9,
        3, 62, 1, entry_rva, 64, 0, 0, 64, 56, 2, 0, 0, 0
    )
    ph_load = struct.pack('<IIQQQQQQ', 1, 7, file_off, min_rva, min_rva, len(payload), len(payload), 0x1000)
    ph_dyn  = struct.pack('<IIQQQQQQ', 2, 6, file_off + (dyn_rva - min_rva), dyn_rva, dyn_rva, len(dyn_bytes), len(dyn_bytes), 8)
    out = bytearray(ehdr + ph_load + ph_dyn).ljust(file_off, b'\0') + payload
    return bytes(out)

def find_got_slots(pe_path, image_base, sym_prefix="__got_"):
    out = subprocess.check_output(['nm', pe_path], text=True)
    slots = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2].startswith(sym_prefix):
            addr = int(parts[0], 16)
            sym = parts[2][len(sym_prefix):]
            slots.append((sym, addr - image_base))
    return slots

def main():
    args = sys.argv[1:]
    mode = args[0]  # --so or --exe
    src = args[1]
    dst = args[2]
    needed = []
    i = 3
    while i < len(args):
        if args[i] == '--needed' and i + 1 < len(args):
            needed.append(args[i + 1]); i += 2
        else:
            i += 1
    data = open(src, 'rb').read()
    _, image_base, _, _, _, _, _ = parse_pe(data)
    glob_imports = find_got_slots(src, image_base) if mode == '--exe' else []
    out = build_elf_dyn(data, needed=needed, glob_imports=glob_imports)
    open(dst, 'wb').write(out)
    print(f"{dst}: ELF64 ET_DYN ({len(out)} bytes, needed={needed}, glob_imports={len(glob_imports)})")

if __name__ == '__main__':
    main()
