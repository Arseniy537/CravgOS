#!/usr/bin/env python3
"""Генерирует бинарный пакет сглаженных пропорциональных шрифтов CFP1 (iso_root/share/fonts.cfp)
для браузера CravgOS 0.12.0 (litehtml): ASCII + Latin-1 + Кириллица + веб-типографика,
размеры 12/14/16/20/24/32 px (Sans Regular, Sans Bold, Mono)."""
import struct, sys, os, ctypes
from ctypes import wintypes

# Диапазоны символов: ASCII, Latin-1, Кириллица (Ёё + А-Яа-я), типографика
CODEPOINTS = sorted(set(
    list(range(0x0020, 0x007F)) +
    list(range(0x00A0, 0x0100)) +
    list(range(0x0400, 0x0460)) +
    [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026,
     0x20AC, 0x20BD, 0x2116, 0x2190, 0x2191, 0x2192, 0x2193, 0x25CF, 0x25CB, 0x25A0, 0xFFFD]
))

# (family_id: 0=sans, 1=mono), (bold: 0/1), (px_size), (Win32 font face name)
FACES = [
    (0, 0, 12, "Segoe UI"),
    (0, 0, 14, "Segoe UI"),
    (0, 0, 16, "Segoe UI"),
    (0, 0, 20, "Segoe UI"),
    (0, 0, 24, "Segoe UI"),
    (0, 0, 32, "Segoe UI"),
    (0, 1, 14, "Segoe UI"),
    (0, 1, 16, "Segoe UI"),
    (0, 1, 20, "Segoe UI"),
    (0, 1, 24, "Segoe UI"),
    (0, 1, 32, "Segoe UI"),
    (1, 0, 13, "Consolas"),
    (1, 0, 16, "Consolas"),
]

class FIXED(ctypes.Structure):
    _fields_ = [("fract", wintypes.WORD), ("value", ctypes.c_short)]

class MAT2(ctypes.Structure):
    _fields_ = [("eM11", FIXED), ("eM12", FIXED), ("eM21", FIXED), ("eM22", FIXED)]

class POINT(ctypes.Structure):
    _fields_ = [("x", wintypes.LONG), ("y", wintypes.LONG)]

class GLYPHMETRICS(ctypes.Structure):
    _fields_ = [
        ("gmBlackBoxX", wintypes.UINT),
        ("gmBlackBoxY", wintypes.UINT),
        ("gmptGlyphOrigin", POINT),
        ("gmCellIncX", ctypes.c_short),
        ("gmCellIncY", ctypes.c_short),
    ]

class TEXTMETRICW(ctypes.Structure):
    _fields_ = [
        ("tmHeight", wintypes.LONG), ("tmAscent", wintypes.LONG), ("tmDescent", wintypes.LONG),
        ("tmInternalLeading", wintypes.LONG), ("tmExternalLeading", wintypes.LONG),
        ("tmAveCharWidth", wintypes.LONG), ("tmMaxCharWidth", wintypes.LONG),
        ("tmWeight", wintypes.LONG), ("tmOverhang", wintypes.LONG),
        ("tmDigitizedAspectX", wintypes.LONG), ("tmDigitizedAspectY", wintypes.LONG),
        ("tmFirstChar", wintypes.WCHAR), ("tmLastChar", wintypes.WCHAR),
        ("tmDefaultChar", wintypes.WCHAR), ("tmBreakChar", wintypes.WCHAR),
        ("tmItalic", wintypes.BYTE), ("tmUnderlined", wintypes.BYTE), ("tmStruckOut", wintypes.BYTE),
        ("tmPitchAndFamily", wintypes.BYTE), ("tmCharSet", wintypes.BYTE),
    ]

def bake_win32(out_path):
    gdi32 = ctypes.windll.gdi32
    gdi32.CreateCompatibleDC.argtypes = [wintypes.HDC]
    gdi32.CreateCompatibleDC.restype = wintypes.HDC
    gdi32.CreateFontW.argtypes = [
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
        wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.LPCWSTR
    ]
    gdi32.CreateFontW.restype = wintypes.HFONT
    gdi32.SelectObject.argtypes = [wintypes.HDC, wintypes.HGDIOBJ]
    gdi32.SelectObject.restype = wintypes.HGDIOBJ
    gdi32.DeleteObject.argtypes = [wintypes.HGDIOBJ]
    gdi32.DeleteDC.argtypes = [wintypes.HDC]
    gdi32.GetTextMetricsW.argtypes = [wintypes.HDC, ctypes.POINTER(TEXTMETRICW)]
    gdi32.GetGlyphOutlineW.argtypes = [
        wintypes.HDC, wintypes.UINT, wintypes.UINT, ctypes.POINTER(GLYPHMETRICS),
        wintypes.DWORD, ctypes.c_void_p, ctypes.POINTER(MAT2)
    ]
    gdi32.GetGlyphOutlineW.restype = wintypes.DWORD

    hdc = gdi32.CreateCompatibleDC(0)
    mat = MAT2(FIXED(0, 1), FIXED(0, 0), FIXED(0, 0), FIXED(0, 1))
    GGO_GRAY8_BITMAP = 6
    GGO_METRICS = 0

    face_entries = []
    glyph_table = bytearray()
    alpha_blob = bytearray()

    for fam, bold, px, fname in FACES:
        hfont = gdi32.CreateFontW(-px, 0, 0, 0, 700 if bold else 400, 0, 0, 0, 1, 0, 0, 4, 0, fname)
        old = gdi32.SelectObject(hdc, hfont)
        tm = TEXTMETRICW()
        gdi32.GetTextMetricsW(hdc, ctypes.byref(tm))
        ascent = max(1, int(tm.tmAscent))
        descent = max(1, int(tm.tmDescent))
        line_h = max(px, int(tm.tmHeight))

        g_start = len(glyph_table) // 12
        g_cnt = 0
        for cp in CODEPOINTS:
            gm = GLYPHMETRICS()
            sz = gdi32.GetGlyphOutlineW(hdc, cp, GGO_GRAY8_BITMAP, ctypes.byref(gm), 0, None, ctypes.byref(mat))
            if sz == 0xFFFFFFFF:
                # пробел или управляющий без контура — берём метрики
                gdi32.GetGlyphOutlineW(hdc, cp, GGO_METRICS, ctypes.byref(gm), 0, None, ctypes.byref(mat))
                bw, bh, xoff, yoff, adv = 0, 0, 0, 0, max(2, int(gm.gmCellIncX))
                a_off = 0
            elif sz == 0:
                bw, bh, xoff, yoff, adv = 0, 0, 0, 0, max(2, int(gm.gmCellIncX))
                a_off = 0
            else:
                buf = (ctypes.c_ubyte * sz)()
                gdi32.GetGlyphOutlineW(hdc, cp, GGO_GRAY8_BITMAP, ctypes.byref(gm), sz, buf, ctypes.byref(mat))
                bw = min(63, int(gm.gmBlackBoxX))
                bh = min(63, int(gm.gmBlackBoxY))
                stride = (int(gm.gmBlackBoxX) + 3) & ~3
                xoff = max(-32, min(32, int(gm.gmptGlyphOrigin.x)))
                yoff = max(-32, min(63, ascent - int(gm.gmptGlyphOrigin.y)))
                adv = max(1, min(63, int(gm.gmCellIncX)))
                a_off = len(alpha_blob)
                for y in range(bh):
                    row_o = y * stride
                    for x in range(bw):
                        v = buf[row_o + x]
                        # GGO_GRAY8_BITMAP: значения 0..64 -> 0..255
                        alpha_blob.append(min(255, (v * 255) // 64))
            # Glyph record (12 bytes): u16 cp, u8 w, u8 h, i8 xoff, i8 yoff, u8 adv, u8 pad, u32 a_off
            glyph_table += struct.pack('<HBBbbBBI', cp, bw, bh, xoff, yoff, adv, 0, a_off)
            g_cnt += 1

        gdi32.SelectObject(hdc, old)
        gdi32.DeleteObject(hfont)
        # Face record (16 bytes): u8 fam, u8 bold, u8 px, u8 ascent, u8 descent, u8 line_h, u16 g_cnt, u32 g_start, u32 res
        face_entries.append(struct.pack('<BBBBBBHII', fam, bold, px, min(255, ascent), min(255, descent), min(255, line_h), g_cnt, g_start, 0))

    gdi32.DeleteDC(hdc)

    # File layout:
    # [Header 20B: "CFP1", u32 nfaces, u32 glyph_off, u32 alpha_off, u32 total_glyphs]
    # [nfaces * 16B] [glyph_table] [alpha_blob]
    nfaces = len(face_entries)
    glyph_off = 20 + nfaces * 16
    alpha_off = glyph_off + len(glyph_table)
    hdr = struct.pack('<4sIIII', b'CFP1', nfaces, glyph_off, alpha_off, len(glyph_table) // 12)
    out = hdr + b''.join(face_entries) + bytes(glyph_table) + bytes(alpha_blob)
    os.makedirs(os.path.dirname(out_path) or '.', exist_ok=True)
    open(out_path, 'wb').write(out)
    print(f"{out_path}: {len(out)} bytes ({nfaces} faces, {len(CODEPOINTS)} glyphs/face)")

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'iso_root/share/fonts.cfp'
    bake_win32(out)
