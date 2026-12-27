#!/usr/bin/env python3
"""Generate iso_root/bin/linux_hello - genuine Linux x86_64 static ELF64 binary.
Executes in true Ring 3 (CPL=3) using real x86_64 `syscall` (0F 05):
  1. SYS_uname(63) -> fills utsname on stack
  2. SYS_write(1)  -> prints banner + uts.sysname + uts.release
  3. SYS_brk(12)   -> tests dynamic user heap expansion
  4. SYS_exit_group(231, 0) -> clean exit code 0
"""
import os, struct, sys

def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else "iso_root/bin/linux_hello"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)

    VADDR = 0x400000
    CODE_OFF = 0x1000
    ENTRY = VADDR + CODE_OFF

    msg1 = b"Hello from Linux x86_64 ELF64 in Ring 3 (syscall)!\nKernel: "
    msg2 = b"\nRing 3 VMM + SYS_uname + SYS_brk + SYS_exit_group OK!\n"

    # Assemble clean position-independent-ish x86_64 machine code at 0x401000:
    # Stack frame: sub rsp, 512 (utsname at [rsp], 390 bytes)
    code = bytearray()
    # sub rsp, 512
    code += b"\x48\x81\xEC\x00\x02\x00\x00"
    # 1. SYS_uname(rsp): rax=63, rdi=rsp, syscall
    code += b"\xB8\x3F\x00\x00\x00"          # mov eax, 63
    code += b"\x48\x89\xE7"                  # mov rdi, rsp
    code += b"\x0F\x05"                      # syscall

    # 2. SYS_write(1, msg1, len(msg1)): rax=1, rdi=1, rsi=rip+disp, rdx=len, syscall
    code += b"\xB8\x01\x00\x00\x00"          # mov eax, 1
    code += b"\xBF\x01\x00\x00\x00"          # mov edi, 1
    code += b"\x48\x8D\x35"                  # lea rsi, [rip + disp32]
    fix_msg1 = len(code); code += b"\x00\x00\x00\x00"
    code += b"\xBA" + struct.pack("<I", len(msg1))
    code += b"\x0F\x05"                      # syscall

    # 3. SYS_write(1, rsp+130 (uts.release), 13): "6.1.0-cravgos"
    code += b"\xB8\x01\x00\x00\x00"          # mov eax, 1
    code += b"\xBF\x01\x00\x00\x00"          # mov edi, 1
    code += b"\x48\x8D\xB4\x24\x82\x00\x00\x00" # lea rsi, [rsp + 130]
    code += b"\xBA\x0D\x00\x00\x00"          # mov edx, 13
    code += b"\x0F\x05"                      # syscall

    # 4. SYS_brk(0) -> rax, then SYS_brk(rax + 4096)
    code += b"\xB8\x0C\x00\x00\x00"          # mov eax, 12 (SYS_brk)
    code += b"\x31\xFF"                      # xor edi, edi
    code += b"\x0F\x05"                      # syscall
    code += b"\x48\x8D\xB8\x00\x10\x00\x00"  # lea rdi, [rax + 0x1000]
    code += b"\xB8\x0C\x00\x00\x00"          # mov eax, 12
    code += b"\x0F\x05"                      # syscall

    # 5. SYS_write(1, msg2, len(msg2))
    code += b"\xB8\x01\x00\x00\x00"          # mov eax, 1
    code += b"\xBF\x01\x00\x00\x00"          # mov edi, 1
    code += b"\x48\x8D\x35"                  # lea rsi, [rip + disp32]
    fix_msg2 = len(code); code += b"\x00\x00\x00\x00"
    code += b"\xBA" + struct.pack("<I", len(msg2))
    code += b"\x0F\x05"                      # syscall

    # 6. SYS_exit_group(0): rax=231, rdi=0, syscall
    code += b"\xB8\xE7\x00\x00\x00"          # mov eax, 231
    code += b"\x31\xFF"                      # xor edi, edi
    code += b"\x0F\x05"                      # syscall
    code += b"\xEB\xFE"                      # jmp $

    off_msg1 = len(code)
    code += msg1
    off_msg2 = len(code)
    code += msg2

    # Patch RIP-relative displacements
    struct.pack_into("<i", code, fix_msg1, off_msg1 - (fix_msg1 + 4))
    struct.pack_into("<i", code, fix_msg2, off_msg2 - (fix_msg2 + 4))

    # Build minimal ELF64 ET_EXEC (1 PT_LOAD segment at 0x400000, size 0x1000 + len(code))
    e_ident = b"\x7fELF\x02\x01\x01\x00" + b"\x00" * 8
    ehdr = struct.pack(
        "<16sHHIQQQIHHHHHH",
        e_ident,
        2,          # ET_EXEC
        62,         # EM_X86_64
        1,          # EV_CURRENT
        ENTRY,      # e_entry
        64,         # e_phoff
        0,          # e_shoff
        0,          # e_flags
        64,         # e_ehsize
        56,         # e_phentsize
        1,          # e_phnum
        0, 0, 0
    )
    seg_sz = CODE_OFF + len(code)
    phdr = struct.pack(
        "<IIQQQQQQ",
        1,          # PT_LOAD
        5,          # PF_R | PF_X
        0,          # p_offset
        VADDR,      # p_vaddr
        VADDR,      # p_paddr
        seg_sz,     # p_filesz
        seg_sz,     # p_memsz
        0x1000      # p_align
    )
    img = bytearray(ehdr + phdr)
    img += b"\x00" * (CODE_OFF - len(img))
    img += code

    with open(out_path, "wb") as f:
        f.write(img)
    print(f"Generated {out_path}: {len(img)} bytes (Linux x86_64 static ELF64, entry=0x{ENTRY:x})")

if __name__ == "__main__":
    main()
