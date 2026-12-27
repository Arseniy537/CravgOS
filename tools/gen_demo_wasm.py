#!/usr/bin/env python3
"""Generate iso_root/share/demo.wasm - valid WebAssembly 1.0 MVP demo binary for CravgWASM.
Exports:
  - main() -> i32: prints greeting via env.print and returns 42
  - on_frame(w: i32, h: i32): renders animated 60 FPS sandbox graphics via env.fill_rect / env.draw_text / env.time_ms
"""
import os, sys

def uleb(n):
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)

def sleb(n):
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if (n == 0 and (b & 0x40) == 0) or (n == -1 and (b & 0x40) != 0):
            out.append(b)
            return bytes(out)
        out.append(b | 0x80)

def vec(items):
    return uleb(len(items)) + b"".join(items)

def sstr(s):
    b = s.encode("utf-8")
    return uleb(len(b)) + b

def section(sec_id, payload):
    return bytes([sec_id]) + uleb(len(payload)) + payload

def func_type(params, results):
    return b"\x60" + uleb(len(params)) + bytes(params) + uleb(len(results)) + bytes(results)

def i32_const(v):
    return b"\x41" + sleb(v)

def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else "iso_root/share/demo.wasm"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)

    I32 = 0x7F
    # Types:
    # 0: (i32, i32, i32, i32, i32) -> ()   [fill_rect, draw_text]
    # 1: () -> i32                         [time_ms, main]
    # 2: (i32) -> i32                      [key_down]
    # 3: (i32, i32) -> ()                  [print, on_frame]
    types = [
        func_type([I32, I32, I32, I32, I32], []),
        func_type([], [I32]),
        func_type([I32], [I32]),
        func_type([I32, I32], []),
    ]

    # Imports (indices 0..4):
    # 0: env.fill_rect (type 0)
    # 1: env.draw_text (type 0)
    # 2: env.time_ms   (type 1)
    # 3: env.key_down  (type 2)
    # 4: env.print     (type 3)
    imports = [
        sstr("env") + sstr("fill_rect") + b"\x00" + uleb(0),
        sstr("env") + sstr("draw_text") + b"\x00" + uleb(0),
        sstr("env") + sstr("time_ms")   + b"\x00" + uleb(1),
        sstr("env") + sstr("key_down")  + b"\x00" + uleb(2),
        sstr("env") + sstr("print")     + b"\x00" + uleb(3),
    ]

    # Defined functions:
    # 5: main     (type 1)
    # 6: on_frame (type 3)
    funcs = [uleb(1), uleb(3)]

    # Memory: 1 page (64 KiB)
    mems = [b"\x00" + uleb(1)]

    # Exports
    exports = [
        sstr("main")     + b"\x00" + uleb(5),
        sstr("on_frame") + b"\x00" + uleb(6),
    ]

    # Data strings in linear memory:
    s_cli = b"Hello from WebAssembly 1.0 Sandbox on CravgOS!"
    s_hdr = b"WebAssembly 1.0 MVP Sandbox (64 KiB isolated RAM)"
    s_sub = b"Safe bytecode: Rust / Zig / C / AssemblyScript -> .wasm"
    off_cli = 16
    off_hdr = 96
    off_sub = 176

    # Function 5: main() -> i32
    #   env.print(off_cli, len(s_cli))
    #   return 42
    code_main = (
        b"\x00" + # 0 locals
        i32_const(off_cli) + i32_const(len(s_cli)) + b"\x10" + uleb(4) +
        i32_const(42) +
        b"\x0B"
    )

    # Function 6: on_frame(local 0 = w, local 1 = h)
    #   local 2 = t = time_ms() / 8
    #   local 3 = x = 20 + (t % (w - 84))
    #   local 4 = y = 80 + ((t * 2) % (h - 140))
    #   draw background, title, subtitle, animated cyan box, pulsing bar
    code_frame = (
        uleb(1) + uleb(3) + bytes([I32]) + # 3 extra i32 locals (2, 3, 4)
        # background fill_rect(0, 0, w, h, 0x121622)
        i32_const(0) + i32_const(0) + b"\x20\x00\x20\x01" + i32_const(0x121622) + b"\x10" + uleb(0) +
        # header banner
        i32_const(0) + i32_const(0) + b"\x20\x00" + i32_const(54) + i32_const(0x1C2338) + b"\x10" + uleb(0) +
        # draw_text(14, 10, off_hdr, len, 0xFFD166)
        i32_const(14) + i32_const(10) + i32_const(off_hdr) + i32_const(len(s_hdr)) + i32_const(0xFFD166) + b"\x10" + uleb(1) +
        # draw_text(14, 30, off_sub, len, 0x8EA4C8)
        i32_const(14) + i32_const(30) + i32_const(off_sub) + i32_const(len(s_sub)) + i32_const(0x8EA4C8) + b"\x10" + uleb(1) +
        # local 2 = time_ms() / 10
        b"\x10" + uleb(2) + i32_const(10) + b"\x6E" + b"\x21\x02" +
        # local 3 = 16 + (local 2 % 340)
        i32_const(16) + b"\x20\x02" + i32_const(340) + b"\x70" + b"\x6A" + b"\x21\x03" +
        # local 4 = 80 + ((local 2 * 2) % 110)
        i32_const(80) + b"\x20\x02" + i32_const(2) + b"\x6C" + i32_const(110) + b"\x70" + b"\x6A" + b"\x21\x04" +
        # animated box 1 (cyan)
        b"\x20\x03\x20\x04" + i32_const(48) + i32_const(36) + i32_const(0x38BDF8) + b"\x10" + uleb(0) +
        # animated box 2 (purple accent)
        b"\x20\x03" + i32_const(10) + b"\x6A" + b"\x20\x04" + i32_const(8) + b"\x6A" + i32_const(28) + i32_const(20) + i32_const(0x8B5CF6) + b"\x10" + uleb(0) +
        # progress bar background at y=h-36
        i32_const(16) + b"\x20\x01" + i32_const(34) + b"\x6B" + b"\x20\x00" + i32_const(32) + b"\x6B" + i32_const(14) + i32_const(0x232B42) + b"\x10" + uleb(0) +
        # progress bar fill: width = (local 2 * 2) % (w - 32)
        i32_const(16) + b"\x20\x01" + i32_const(34) + b"\x6B" +
        b"\x20\x02" + i32_const(2) + b"\x6C" + b"\x20\x00" + i32_const(32) + b"\x6B" + b"\x70" +
        i32_const(14) + i32_const(0x22C55E) + b"\x10" + uleb(0) +
        b"\x0B"
    )

    codes = [
        uleb(len(code_main)) + code_main,
        uleb(len(code_frame)) + code_frame,
    ]

    data_segs = [
        b"\x00" + i32_const(off_cli) + b"\x0B" + uleb(len(s_cli)) + s_cli,
        b"\x00" + i32_const(off_hdr) + b"\x0B" + uleb(len(s_hdr)) + s_hdr,
        b"\x00" + i32_const(off_sub) + b"\x0B" + uleb(len(s_sub)) + s_sub,
    ]

    wasm = (
        b"\x00asm\x01\x00\x00\x00"
        + section(1, vec(types))
        + section(2, vec(imports))
        + section(3, vec(funcs))
        + section(5, vec(mems))
        + section(7, vec(exports))
        + section(10, vec(codes))
        + section(11, vec(data_segs))
    )
    with open(out_path, "wb") as f:
        f.write(wasm)
    print(f"Generated {out_path}: {len(wasm)} bytes")

if __name__ == "__main__":
    main()
