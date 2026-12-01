#!/usr/bin/env python3
"""Встраивает Lua и WM пакеты из stas-repo/ в ядро для офлайн-режима (stas repo offline / wm).
Запуск: python3 tools/stas_embed.py  ->  stas_lua_pkgs.h (подключается из stas.h)."""
import hashlib, os, re

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
d = os.path.join(root, 'stas-repo')

def cstr(data):
    out = []
    for line in data.decode('ascii').split('\n'):
        out.append('"' + line.replace('\\', '\\\\').replace('"', '\\"').replace('?', '\\?') + '\\n"')
    if data.endswith(b'\n'):
        out.pop()
    return '\n    '.join(out) if out else '""'

def cbytes(data):
    lines = []
    for i in range(0, len(data), 16):
        lines.append(','.join('0x%02x' % b for b in data[i:i+16]))
    return ',\n    '.join(lines)

def lz_comp(data):
    out = bytearray()
    i, n = 0, len(data)
    while i < n:
        blk = bytearray()
        flags = 0
        for b in range(8):
            if i >= n:
                break
            best_l, best_d = 0, 0
            start = max(0, i - 2047)
            max_l = min(34, n - i)
            if max_l >= 3:
                w = data[start:i]
                sub = data[i:i+3]
                p = w.rfind(sub)
                while p >= 0:
                    l = 3
                    while l < max_l and data[start + p + l] == data[i + l]:
                        l += 1
                    if l > best_l:
                        best_l, best_d = l, i - (start + p)
                    if best_l == 34:
                        break
                    p = w.rfind(sub, 0, p)
            if best_l >= 3:
                flags |= (1 << b)
                blk.append(((best_l - 3) << 3) | (best_d >> 8))
                blk.append(best_d & 255)
                i += best_l
            else:
                blk.append(data[i])
                i += 1
        out.append(flags)
        out += blk
    return bytes(out)

descs = {}
idx_path = os.path.join(d, 'index.txt')
if os.path.exists(idx_path):
    for line in open(idx_path, 'r', encoding='utf-8', errors='replace'):
        parts = line.strip().split(None, 3)
        if len(parts) == 4:
            descs[parts[0]] = parts[3]

idx, pk = [], []
for f in sorted(os.listdir(d)):
    if not f.endswith('.stp'):
        continue
    data = open(os.path.join(d, f), 'rb').read()
    is_lua = data.startswith(b'--lua')
    is_bun = data.startswith(b'--stas-bundle')
    if not is_lua and not is_bun:
        continue
    name = f[:-4]
    desc = descs.get(name, name)
    if desc == name and is_lua:
        for first in data.split(b'\n')[:4]:
            m = re.match(r'--\s*' + re.escape(name) + r'\s*-\s*(.*)', first.decode())
            if m:
                desc = m.group(1).strip()
                break
    idx.append('%s %s %d %s' % (name, hashlib.sha256(data).hexdigest(), len(data), desc))
    if is_bun or len(data) > 1024:
        comp = lz_comp(data)
        pk.append((f, comp, len(comp), len(data), True))
    else:
        pk.append((f, data, 0, len(data), False))

o = ['/* создано tools/stas_embed.py - не править вручную: пакеты для офлайн-режима stas */']
o.append('static const char STAS_LUA_INDEX[] =\n    ' + '\n    '.join('"%s\\n"' % l for l in idx) + ';')
for i, (f, payload, clen, rlen, is_bin) in enumerate(pk):
    if is_bin:
        o.append('static const u8 STAS_LUA_PKG_%d[] = {\n    %s\n};' % (i, cbytes(payload)))
    else:
        o.append('static const char STAS_LUA_PKG_%d[] =\n    %s;' % (i, cstr(payload)))
o.append('#define STAS_LUA_NPKGS %d' % len(pk))
o.append('static const struct { const char *file; const void *data; int clen, rlen; } STAS_LUA_PKGS[] = {')
for i, (f, payload, clen, rlen, is_bin) in enumerate(pk):
    o.append('    {"%s", STAS_LUA_PKG_%d, %d, %d},' % (f, i, clen, rlen))
o.append('};')
open(os.path.join(root, 'stas_lua_pkgs.h'), 'w', newline='\n').write('\n'.join(o) + '\n')
print('stas_lua_pkgs.h: %d packages' % len(pk))
