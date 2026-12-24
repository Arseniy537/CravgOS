#!/usr/bin/env python3
"""Упаковывает слинкованный C/C++ бинарник (PE32+ из MinGW или ELF64 из Linux) в стандартный релоцируемый ELF64 (ET_DYN)."""
import struct, sys

SKIP_PE_SECS = {'.reloc', '.edata', '.idata', '.pdata', '.xdata', '.rsrc', '.debug'}

def convert_pe_to_elf64(data: bytes) -> bytes:
    pe_off = struct.unpack_from('<I', data, 0x3C)[0]
    if data[pe_off:pe_off+4] != b'PE\0\0':
        raise ValueError("Invalid PE signature")
    machine, nsec = struct.unpack_from('<HH', data, pe_off + 4)
    if machine != 0x8664:
        raise ValueError(f"Expected x86_64 PE (0x8664), got {hex(machine)}")
    opt_sz = struct.unpack_from('<H', data, pe_off + 20)[0]
    opt_off = pe_off + 24
    magic = struct.unpack_from('<H', data, opt_off)[0]
    if magic != 0x20B:
        raise ValueError(f"Expected PE32+ (0x20B), got {hex(magic)}")

    entry_rva = struct.unpack_from('<I', data, opt_off + 16)[0]
    image_base = struct.unpack_from('<Q', data, opt_off + 24)[0]
    n_rva = struct.unpack_from('<I', data, opt_off + 108)[0]
    dd_off = opt_off + 112
    reloc_rva, reloc_sz = (0, 0)
    if n_rva > 5:
        reloc_rva, reloc_sz = struct.unpack_from('<II', data, dd_off + 5 * 8)

    sec_off = opt_off + opt_sz
    secs = []
    reloc_raw = b''
    for i in range(nsec):
        o = sec_off + i * 40
        raw_name = data[o:o+8].split(b'\0', 1)[0].decode('ascii', errors='ignore')
        vsize, vaddr, rsize, rptr = struct.unpack_from('<IIII', data, o + 8)
        chars = struct.unpack_from('<I', data, o + 36)[0]
        if raw_name == '.reloc' or (reloc_rva and vaddr == reloc_rva):
            reloc_raw = data[rptr:rptr + (reloc_sz if reloc_sz else min(vsize, rsize))]
            continue
        if any(raw_name.startswith(p) for p in SKIP_PE_SECS):
            continue
        if chars & 0x02000000:  # IMAGE_SCN_MEM_DISCARDABLE
            continue
        secs.append((raw_name, vaddr, max(vsize, rsize), rsize, rptr, chars))

    if not secs:
        raise ValueError("No loadable PE sections found")

    min_rva = min(s[1] for s in secs)
    max_init_rva = min_rva
    max_mem_rva = min_rva
    for name, va, vsz, rsz, rptr, chars in secs:
        end_m = va + vsz
        if end_m > max_mem_rva:
            max_mem_rva = end_m
        if rsz > 0 and rptr > 0 and (chars & 0x80) == 0:  # not pure BSS
            end_i = va + min(vsz, rsz)
            if end_i > max_init_rva:
                max_init_rva = end_i

    # Для простоты помещаем .rela.dyn и .dynamic сразу после max_mem_rva (выровнено по 16 байт),
    # значит всё до max_mem_rva нулями (включая .bss) будет в одном PT_LOAD сегменте — быстро и надёжно!
    img_sz = (max_mem_rva - min_rva + 15) & ~15
    img = bytearray(img_sz)
    for name, va, vsz, rsz, rptr, chars in secs:
        if rsz > 0 and rptr > 0 and (chars & 0x80) == 0:
            n = min(vsz, rsz)
            off = va - min_rva
            img[off:off+n] = data[rptr:rptr+n]

    # Парсим PE Base Relocations -> ELF64 Elf64_Rela (R_X86_64_RELATIVE = 8)
    relas = []
    pos = 0
    while pos + 8 <= len(reloc_raw):
        page_rva, blk_sz = struct.unpack_from('<II', reloc_raw, pos)
        if blk_sz < 8 or pos + blk_sz > len(reloc_raw):
            break
        n_ent = (blk_sz - 8) // 2
        for k in range(n_ent):
            ent = struct.unpack_from('<H', reloc_raw, pos + 8 + k * 2)[0]
            rtype = ent >> 12
            roff = ent & 0xFFF
            if rtype == 0:
                continue  # IMAGE_REL_BASED_ABSOLUTE (padding)
            if rtype == 10:  # IMAGE_REL_BASED_DIR64
                rva = page_rva + roff
                if min_rva <= rva <= max_mem_rva - 8:
                    cur_val = struct.unpack_from('<Q', img, rva - min_rva)[0]
                    addend = cur_val - image_base
                    relas.append((rva, 8, addend))
            else:
                raise ValueError(f"Unsupported PE relocation type {rtype} at RVA {hex(page_rva + roff)}")
        pos += blk_sz

    rela_rva = min_rva + len(img)
    rela_bytes = bytearray()
    for r_off, r_type, r_add in relas:
        rela_bytes += struct.pack('<QQq', r_off, r_type, r_add)

    dyn_rva = rela_rva + len(rela_bytes)
    dyn_entries = [
        (7, rela_rva),           # DT_RELA
        (8, len(rela_bytes)),    # DT_RELASZ
        (9, 24),                 # DT_RELAENT
        (0, 0),                  # DT_NULL
    ]
    dyn_bytes = bytearray()
    for tag, val in dyn_entries:
        dyn_bytes += struct.pack('<qQ', tag, val)

    payload = bytes(img) + bytes(rela_bytes) + bytes(dyn_bytes)
    hdr_sz = 64 + 2 * 56  # Elf64_Ehdr + 2 * Elf64_Phdr
    file_off = 0x1000     # выравниваем сегмент на границу страницы 4096

    ehdr = struct.pack(
        '<16sHHIQQQIHHHHHH',
        b'\x7fELF\x02\x01\x01' + b'\x00' * 9,
        3,           # ET_DYN
        62,          # EM_X86_64
        1,           # EV_CURRENT
        entry_rva,   # e_entry
        64,          # e_phoff
        0,           # e_shoff
        0,           # e_flags
        64,          # e_ehsize
        56,          # e_phentsize
        2,           # e_phnum (PT_LOAD + PT_DYNAMIC)
        0, 0, 0
    )
    ph_load = struct.pack(
        '<IIQQQQQQ',
        1,              # PT_LOAD
        7,              # PF_R | PF_W | PF_X
        file_off,       # p_offset
        min_rva,        # p_vaddr
        min_rva,        # p_paddr
        len(payload),   # p_filesz
        len(payload),   # p_memsz
        0x1000          # p_align
    )
    ph_dyn = struct.pack(
        '<IIQQQQQQ',
        2,                                  # PT_DYNAMIC
        6,                                  # PF_R | PF_W
        file_off + (dyn_rva - min_rva),     # p_offset
        dyn_rva,                            # p_vaddr
        dyn_rva,                            # p_paddr
        len(dyn_bytes),                     # p_filesz
        len(dyn_bytes),                     # p_memsz
        8                                   # p_align
    )

    out = bytearray(ehdr + ph_load + ph_dyn)
    out = out.ljust(file_off, b'\0') + payload
    return bytes(out)

def main():
    if len(sys.argv) != 3:
        print("usage: mkelf.py <input.pe_or_elf> <output.elf>")
        sys.exit(1)
    src, dst = sys.argv[1], sys.argv[2]
    data = open(src, 'rb').read()
    if data[:4] == b'\x7fELF':
        if data[4] != 2 or struct.unpack_from('<H', data, 18)[0] != 62:
            raise ValueError("Input ELF is not x86_64")
        open(dst, 'wb').write(data)
        print(f"{dst}: ELF64 passthrough ({len(data)} bytes)")
    elif data[:2] == b'MZ':
        elf = convert_pe_to_elf64(data)
        open(dst, 'wb').write(elf)
        print(f"{dst}: PE32+ -> ELF64 ET_DYN ({len(elf)} bytes)")
    else:
        raise ValueError(f"Unknown executable format in {src}")

if __name__ == '__main__':
    main()
