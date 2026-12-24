#!/usr/bin/env python3
"""Собирает гибридный загрузочный ISO (ISO9660 + El Torito: BIOS x86_64 + UEFI x86_64 + каталог --tree)."""
import struct, sys, os, datetime

SEC = 2048

def make_efiboot_img(efi_bytes):
    sec_size = 512
    total_secs = 2880  # 1.44 MB standard floppy FAT12 image
    img = bytearray(total_secs * sec_size)

    img[0:3] = b'\xeb\x3c\x90'
    img[3:11] = b'MSWIN4.1'
    struct.pack_into('<HBHBHHBHHHII', img, 11,
        sec_size, 1, 1, 2, 224, total_secs, 0xF0, 9, 18, 2, 0, 0)
    img[36:38] = b'\x00\x00'
    img[38] = 0x29
    img[39:43] = b'\x12\x34\x56\x78'
    img[43:54] = b'CRAVGOS EFI'
    img[54:62] = b'FAT12   '
    img[510:512] = b'\x55\xaa'

    fat1_offset = 1 * sec_size
    fat2_offset = 10 * sec_size
    root_offset = 19 * sec_size
    data_offset = 33 * sec_size

    def set_fat12(fat, cluster, val):
        idx = (cluster * 3) // 2
        if cluster % 2 == 0:
            fat[idx] = val & 0xFF
            fat[idx+1] = (fat[idx+1] & 0xF0) | ((val >> 8) & 0x0F)
        else:
            fat[idx] = (fat[idx] & 0x0F) | ((val << 4) & 0xF0)
            fat[idx+1] = (val >> 4) & 0xFF

    fat = bytearray(9 * sec_size)
    fat[0] = 0xF0; fat[1] = 0xFF; fat[2] = 0xFF

    def make_entry(name, ext, attr, cluster, size):
        e = bytearray(32)
        e[0:8] = name.ljust(8).encode('ascii')
        e[8:11] = ext.ljust(3).encode('ascii')
        e[11] = attr
        struct.pack_into('<H', e, 26, cluster)
        struct.pack_into('<I', e, 28, size)
        return e

    img[root_offset:root_offset+32] = make_entry('EFI', '', 0x10, 2, 0)

    c2_off = data_offset + (2 - 2) * sec_size
    img[c2_off:c2_off+32] = make_entry('.', '', 0x10, 2, 0)
    img[c2_off+32:c2_off+64] = make_entry('..', '', 0x10, 0, 0)
    img[c2_off+64:c2_off+96] = make_entry('BOOT', '', 0x10, 3, 0)

    c3_off = data_offset + (3 - 2) * sec_size
    img[c3_off:c3_off+32] = make_entry('.', '', 0x10, 3, 0)
    img[c3_off+32:c3_off+64] = make_entry('..', '', 0x10, 2, 0)
    img[c3_off+64:c3_off+96] = make_entry('BOOTX64', 'EFI', 0x20, 4, len(efi_bytes))

    c_cur = 4
    set_fat12(fat, 2, 0xFFF)
    set_fat12(fat, 3, 0xFFF)
    efi_pos = 0
    while efi_pos < len(efi_bytes):
        chunk = efi_bytes[efi_pos:efi_pos+sec_size]
        c_off = data_offset + (c_cur - 2) * sec_size
        img[c_off:c_off+len(chunk)] = chunk
        efi_pos += sec_size
        if efi_pos < len(efi_bytes):
            set_fat12(fat, c_cur, c_cur + 1)
            c_cur += 1
        else:
            set_fat12(fat, c_cur, 0xFFF)

    img[fat1_offset:fat1_offset+len(fat)] = fat
    img[fat2_offset:fat2_offset+len(fat)] = fat
    return img

def iso_name(name, is_dir):
    s = name.upper()
    out = []
    for ch in s:
        if ('A' <= ch <= 'Z') or ('0' <= ch <= '9') or ch in ('_', '.', '-'):
            out.append('_' if ch == '-' else ch)
        else:
            out.append('_')
    res = ''.join(out)[:31]
    return res.encode('ascii') if is_dir else (res + ';1').encode('ascii')

def main():
    args = sys.argv[1:]
    tree_dir = None
    pos = []
    i = 0
    while i < len(args):
        if args[i] == '--tree' and i + 1 < len(args):
            tree_dir = args[i + 1]
            i += 2
        else:
            pos.append(args[i])
            i += 1
    if len(pos) < 2:
        print("usage: mkiso.py cravgos.img cravgos.iso [bootx64.efi] [--tree iso_root]")
        sys.exit(1)

    img = bytearray(open(pos[0], 'rb').read())
    out = pos[1]
    efi_path = pos[2] if len(pos) > 2 else ('bootx64.efi' if os.path.exists('bootx64.efi') else None)

    efiboot = None
    if efi_path and os.path.exists(efi_path):
        efi_bytes = open(efi_path, 'rb').read()
        efiboot = make_efiboot_img(efi_bytes)

    now = datetime.datetime.now(datetime.timezone.utc)
    def b32(n): return struct.pack('<I', n) + struct.pack('>I', n)
    def b16(n): return struct.pack('<H', n) + struct.pack('>H', n)
    def pad(s, n): return s.encode('latin1').ljust(n, b' ')
    def dt7(): return bytes([now.year - 1900, now.month, now.day, now.hour, now.minute, now.second, 0])
    def dt17(): return now.strftime('%Y%m%d%H%M%S').encode('ascii') + b'00\x00'
    def dirrec(extent, length, flags, name):
        L = 33 + len(name)
        L += L % 2
        r = bytes([L, 0]) + b32(extent) + b32(length) + dt7() + bytes([flags, 0, 0]) + b16(1) + bytes([len(name)]) + name
        return r.ljust(L, b'\0')

    def pack_dir_records(recs):
        """Упаковывает записи каталога по 2048-байтным секторам без пересечения границ сектора."""
        buf = bytearray()
        cur = bytearray()
        for r in recs:
            if len(cur) + len(r) > SEC:
                buf += cur.ljust(SEC, b'\0')
                cur = bytearray()
            cur += r
        buf += cur.ljust(SEC, b'\0')
        return buf

    # Дерево дополнительных файлов/каталогов (--tree)
    class Node:
        def __init__(self, name, is_dir, data=b''):
            self.name = name
            self.is_dir = is_dir
            self.data = data
            self.children = []
            self.parent = None
            self.lba = 0
            self.size = len(data)
            self.raw_dir = b''

    root_node = Node('', True)
    root_node.parent = root_node

    def scan_tree(path, parent):
        for entry in sorted(os.listdir(path)):
            full = os.path.join(path, entry)
            if os.path.isdir(full):
                nd = Node(entry, True)
                nd.parent = parent
                parent.children.append(nd)
                scan_tree(full, nd)
            elif os.path.isfile(full):
                nd = Node(entry, False, open(full, 'rb').read())
                nd.parent = parent
                parent.children.append(nd)

    if tree_dir and os.path.isdir(tree_dir):
        scan_tree(tree_dir, root_node)

    # Распределение LBA:
    # 0..15: пустая область, 16: PVD, 17: BRVD, 18: Term, 19: PTL, 20: PTM, 21: RootDir (1+ секторов? держим LBA 21..), 22: El Torito Cat
    # Чтобы LBA 22 оставался Boot Catalog и LBA 23 оставался IMG_SEC, корневой каталог занимает 1 сектор (до ~40 записей в корне),
    # а подкаталоги (/BIN, /SHARE и т.д.) могут занимать сколько угодно секторов после EFIBOOT.IMG!
    IMG_SEC = 23
    img_sectors = -(-len(img) // SEC)
    struct.pack_into('<HH', img, 2, IMG_SEC, img_sectors)

    efi_sectors = -(-len(efiboot) // SEC) if efiboot else 0
    EFI_SEC = IMG_SEC + img_sectors
    next_lba = EFI_SEC + efi_sectors

    # Собираем все подкаталоги (BFS для Path Table) и файлы из --tree
    dirs_bfs = [root_node]
    all_files = []
    q = [root_node]
    while q:
        d = q.pop(0)
        for ch in d.children:
            if ch.is_dir:
                dirs_bfs.append(ch)
                q.append(ch)
            else:
                all_files.append(ch)

    # Сначала выделяем LBA для всех файлов
    for f in all_files:
        f.lba = next_lba
        f.size = len(f.data)
        next_lba += max(1, -(-f.size // SEC))

    # Затем выделяем LBA для подкаталогов (кроме корня, который на LBA 21)
    root_node.lba = 21
    root_node.size = SEC
    for d in dirs_bfs[1:]:
        # оцениваем размер каталога в секторах
        tmp_recs = [dirrec(0, SEC, 2, b'\x00'), dirrec(0, SEC, 2, b'\x01')]
        for ch in d.children:
            tmp_recs.append(dirrec(0, ch.size, 2 if ch.is_dir else 0, iso_name(ch.name, ch.is_dir)))
        d.size = len(pack_dir_records(tmp_recs))
        d.lba = next_lba
        next_lba += d.size // SEC

    # Теперь заполняем реальные записи всех подкаталогов
    for d in dirs_bfs[1:]:
        recs = [
            dirrec(d.lba, d.size, 2, b'\x00'),
            dirrec(d.parent.lba, d.parent.size, 2, b'\x01'),
        ]
        for ch in d.children:
            recs.append(dirrec(ch.lba, ch.size, 2 if ch.is_dir else 0, iso_name(ch.name, ch.is_dir)))
        d.raw_dir = pack_dir_records(recs)
        assert len(d.raw_dir) == d.size

    # Корневой каталог (LBA 21, 1 сектор)
    root_recs = [
        dirrec(21, SEC, 2, b'\x00'),
        dirrec(21, SEC, 2, b'\x01'),
        dirrec(IMG_SEC, len(img), 0, b'CRAVGOS.BIN;1'),
    ]
    if efiboot:
        root_recs.append(dirrec(EFI_SEC, len(efiboot), 0, b'EFIBOOT.IMG;1'))
    for ch in root_node.children:
        root_recs.append(dirrec(ch.lba, ch.size, 2 if ch.is_dir else 0, iso_name(ch.name, ch.is_dir)))
    rootdir = pack_dir_records(root_recs)
    assert len(rootdir) == SEC, "root directory overflowed 1 sector; put files inside subdirectories like /bin or /share"

    # Path tables (L-table & M-table)
    ptl_data = bytearray()
    ptm_data = bytearray()
    idx_map = {d: idx + 1 for idx, d in enumerate(dirs_bfs)}
    for d in dirs_bfs:
        nm = b'\x00' if d is root_node else iso_name(d.name, True)
        pidx = idx_map[d.parent]
        el = struct.pack('<BBIH', len(nm), 0, d.lba, pidx) + nm + (b'\x00' if len(nm) % 2 else b'')
        em = struct.pack('>BBIH', len(nm), 0, d.lba, pidx) + nm + (b'\x00' if len(nm) % 2 else b'')
        ptl_data += el
        ptm_data += em
    pt_size = len(ptl_data)
    assert pt_size <= SEC
    ptl = ptl_data.ljust(SEC, b'\0')
    ptm = ptm_data.ljust(SEC, b'\0')

    total = next_lba
    root = dirrec(21, SEC, 2, b'\x00')

    pvd = bytearray(SEC)
    pvd[0] = 1; pvd[1:6] = b'CD001'; pvd[6] = 1
    pvd[8:40] = pad('', 32); pvd[40:72] = pad('CRAVGOS_64', 32)
    pvd[80:88] = b32(total)
    pvd[120:124] = b16(1); pvd[124:128] = b16(1); pvd[128:132] = b16(SEC)
    pvd[132:140] = b32(pt_size)
    pvd[140:144] = struct.pack('<I', 19)
    pvd[148:152] = struct.pack('>I', 20)
    pvd[156:190] = root
    for off, n in ((190, 128), (318, 128), (446, 128), (574, 128), (702, 37), (739, 37), (776, 37)):
        pvd[off:off + n] = pad('', n)
    pvd[813:830] = dt17(); pvd[830:847] = dt17()
    pvd[847:864] = b'0' * 16 + b'\x00'; pvd[864:881] = dt17()
    pvd[881] = 1

    brvd = bytearray(SEC)
    brvd[0] = 0; brvd[1:6] = b'CD001'; brvd[6] = 1
    brvd[7:39] = b'EL TORITO SPECIFICATION'.ljust(32, b'\0')
    brvd[71:75] = struct.pack('<I', 22)

    term = bytearray(SEC); term[0] = 255; term[1:6] = b'CD001'; term[6] = 1

    cat = bytearray(SEC)
    v = bytearray(32); v[0] = 1; v[1] = 0; v[4:28] = b'CRAVGOS'.ljust(24, b'\0'); v[30] = 0x55; v[31] = 0xAA
    s = sum(struct.unpack('<16H', bytes(v))) & 0xFFFF
    v[28:30] = struct.pack('<H', (-s) & 0xFFFF)

    e = bytearray(32); e[0] = 0x88; e[1] = 0
    e[6:8] = struct.pack('<H', 4); e[8:12] = struct.pack('<I', IMG_SEC)

    cat[0:32] = v; cat[32:64] = e

    if efiboot:
        sh = bytearray(32)
        sh[0] = 0x91; sh[1] = 0xEF
        sh[2:4] = struct.pack('<H', 1)
        sh[4:28] = b'EFI'.ljust(24, b'\0')

        se = bytearray(32)
        se[0] = 0x88; se[1] = 0
        se[6:8] = struct.pack('<H', len(efiboot) // 512)
        se[8:12] = struct.pack('<I', EFI_SEC)

        cat[64:96] = sh
        cat[96:128] = se

    iso = bytearray(16 * SEC)
    for sec in (pvd, brvd, term, ptl, ptm, rootdir, cat):
        iso += sec
    iso += img.ljust(img_sectors * SEC, b'\0')
    if efiboot:
        iso += efiboot.ljust(efi_sectors * SEC, b'\0')
    for f in all_files:
        sec_sz = max(1, -(-f.size // SEC)) * SEC
        iso += f.data.ljust(sec_sz, b'\0')
    for d in dirs_bfs[1:]:
        iso += d.raw_dir

    assert len(iso) == total * SEC, f"size mismatch: {len(iso)} vs {total * SEC}"
    open(out, 'wb').write(iso)
    extra = f", {len(all_files)} extra file(s) from {tree_dir}" if all_files else ""
    print(f"{out}: {len(iso)} bytes, BIOS boot image {len(img)} bytes ({img_sectors} sectors)" +
          (f", UEFI EFI image {len(efiboot)} bytes ({efi_sectors} sectors)" if efiboot else "") + extra)

if __name__ == '__main__':
    main()
