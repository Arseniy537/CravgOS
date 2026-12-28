# Сборка Cravgos x86_64: нужны gcc, g++, binutils и python
CFLAGS = -I. -m64 -mgeneral-regs-only -ffreestanding -fno-pie -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -fno-tree-loop-distribute-patterns -fno-optimize-sibling-calls -Os -Wall -Wextra
CXXFLAGS_APP = -I. -Isdk -m64 -std=c++17 -fno-exceptions -fno-rtti -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-tree-loop-distribute-patterns -Os -DCRAVGOS_APP=1 -DLITEHTML_NO_THREADS=1 -D_GLIBCXX_EXTERN_TEMPLATE=0 -D_CRTIMP= -DNDEBUG -Wall -Wextra -Wno-unused-parameter

ifeq ($(OS),Windows_NT)
    PYTHON ?= python
    LDFLAGS ?= --image-base 0x0
    APP_LDFLAGS = --image-base 0x10000000 --dynamicbase --gc-sections -T sdk/app_pe.ld
    RM ?= del /f /q 2>nul || exit 0
else
    PYTHON ?= python3
    LDFLAGS ?= -m elf_x86_64
    CXXFLAGS_APP += -fPIC
    APP_LDFLAGS = -m elf_x86_64 -pie --gc-sections -T sdk/app_elf.ld
    RM ?= rm -rf
endif

NATIVE_APPS = iso_root/bin/hello.elf iso_root/bin/demo.elf iso_root/bin/liteweb.elf iso_root/bin/cravgview.elf iso_root/bin/cravgmedia.elf iso_root/bin/cravgstore.elf iso_root/bin/cravgemu.elf iso_root/bin/cravgwasm.elf

all: bootx64.efi $(NATIVE_APPS) cravgos.iso cravgos.bin

bootx64.efi: boot_efi.c version.h
	gcc -nostdlib -m64 -O2 "-Wl,--subsystem,10" -e efi_main $< -o $@

sdk/cravg_rt.o: sdk/cravg_rt.cpp sdk/cravg_sdk.h cravg_abi.h
	g++ $(CXXFLAGS_APP) -c $< -o $@

sdk/cravg_stl_rt.o: sdk/cravg_stl_rt.cpp sdk/cravg_sdk.h cravg_abi.h
	g++ $(CXXFLAGS_APP) -c $< -o $@

build/litehtml/liblitehtml.a: tools/build_litehtml.py
	$(PYTHON) tools/build_litehtml.py

iso_root/share/fonts.cfp: tools/gen_fontpack.py
	$(PYTHON) tools/gen_fontpack.py $@

iso_root/bin/hello.elf: apps/hello.cpp sdk/cravg_rt.o sdk/cravg_sdk.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/hello.o
	ld $(APP_LDFLAGS) -o apps/hello.raw sdk/cravg_rt.o apps/hello.o
	$(PYTHON) tools/mkelf.py apps/hello.raw $@

iso_root/bin/demo.elf: apps/cravgdemo.cpp sdk/cravg_rt.o sdk/cravg_sdk.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/cravgdemo.o
	ld $(APP_LDFLAGS) -o apps/cravgdemo.raw sdk/cravg_rt.o apps/cravgdemo.o
	$(PYTHON) tools/mkelf.py apps/cravgdemo.raw $@

iso_root/bin/liteweb.elf: apps/liteweb.cpp apps/fontpack.h apps/webp_dec.h sdk/cravg_rt.o sdk/cravg_stl_rt.o build/litehtml/liblitehtml.a tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -Ithird_party/litehtml/include -Ithird_party/litehtml/include/litehtml -c $< -o apps/liteweb.o
	ld $(APP_LDFLAGS) -o apps/liteweb.raw sdk/cravg_rt.o sdk/cravg_stl_rt.o apps/liteweb.o build/litehtml/liblitehtml.a
	$(PYTHON) tools/mkelf.py apps/liteweb.raw $@

iso_root/bin/cravgview.elf: apps/cravgview.cpp apps/webp_dec.h sdk/cravg_rt.o sdk/cravg_sdk.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/cravgview.o
	ld $(APP_LDFLAGS) -o apps/cravgview.raw sdk/cravg_rt.o apps/cravgview.o
	$(PYTHON) tools/mkelf.py apps/cravgview.raw $@

apps/media_codecs.o: apps/media_codecs.c apps/media_codecs.h third_party/media/minimp3.h third_party/media/pl_mpeg.h third_party/media/stb_vorbis.c
	gcc -I. -Isdk -m64 -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-tree-loop-distribute-patterns -Os -DCRAVGOS_APP=1 -D_CRTIMP= -DNDEBUG -w -c $< -o $@

iso_root/bin/cravgmedia.elf: apps/cravgmedia.cpp apps/media_codecs.o apps/media_codecs.h sdk/cravg_rt.o sdk/cravg_stl_rt.o sdk/cravg_sdk.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/cravgmedia.o
	ld $(APP_LDFLAGS) -o apps/cravgmedia.raw sdk/cravg_rt.o sdk/cravg_stl_rt.o apps/media_codecs.o apps/cravgmedia.o
	$(PYTHON) tools/mkelf.py apps/cravgmedia.raw $@

iso_root/bin/cravgstore.elf: apps/cravgstore.cpp sdk/cravg_rt.o sdk/cravg_sdk.h sdk/cravg_ui.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/cravgstore.o
	ld $(APP_LDFLAGS) -o apps/cravgstore.raw sdk/cravg_rt.o apps/cravgstore.o
	$(PYTHON) tools/mkelf.py apps/cravgstore.raw $@

iso_root/bin/cravgemu.elf: apps/cravgemu.cpp sdk/cravg_rt.o sdk/cravg_sdk.h sdk/cravg_ui.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/cravgemu.o
	ld $(APP_LDFLAGS) -o apps/cravgemu.raw sdk/cravg_rt.o apps/cravgemu.o
	$(PYTHON) tools/mkelf.py apps/cravgemu.raw $@

iso_root/bin/cravgwasm.elf: apps/cravgwasm.cpp sdk/cravg_rt.o sdk/cravg_sdk.h sdk/cravg_ui.h cravg_abi.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	g++ $(CXXFLAGS_APP) -c $< -o apps/cravgwasm.o
	ld $(APP_LDFLAGS) -o apps/cravgwasm.raw sdk/cravg_rt.o apps/cravgwasm.o
	$(PYTHON) tools/mkelf.py apps/cravgwasm.raw $@

iso_root/share/demo.wasm: tools/gen_demo_wasm.py
	$(PYTHON) tools/gen_demo_wasm.py $@

iso_root/bin/linux_hello: tools/gen_linux_hello.py
	$(PYTHON) tools/gen_linux_hello.py $@

iso_root/bin/lx_ddnet_test: apps/lx_ddnet_test.c apps/lx_sys.h tools/mkelf.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	gcc -m64 -mabi=sysv -ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -Os -Wall -Wextra -c apps/lx_ddnet_test.c -o apps/lx_ddnet_test.o
	ld $(APP_LDFLAGS) -o apps/lx_ddnet_test.raw apps/lx_ddnet_test.o
	$(PYTHON) tools/mkelf.py apps/lx_ddnet_test.raw $@

iso_root/lib/libcravgmath.so: apps/libcravgmath.c tools/mkso.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/lib', exist_ok=True)"
	gcc -m64 -mabi=sysv -shared -nostdlib -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -Os -Wall -Wextra -Wl,--dynamicbase -Wl,--image-base,0x10000000 apps/libcravgmath.c -o apps/libcravgmath.dll
	$(PYTHON) tools/mkso.py --so apps/libcravgmath.dll $@

iso_root/lib/libcravg_linux.so: apps/libcravg_linux.c apps/lx_rt_sys.h apps/lx_rt_math.h apps/lx_rt_stdio.h apps/lx_rt_pthread.h tools/mkso.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/lib', exist_ok=True)"
	gcc -m64 -mabi=sysv -shared -nostdlib -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -O2 -Wall -Wextra -Wno-unused-parameter -Werror=pointer-to-int-cast -Werror=int-to-pointer-cast "-Wl,--dynamicbase" "-Wl,--image-base,0x10000000" "-Wl,-e,__libc_start_main" apps/libcravg_linux.c -o apps/libcravg_linux.dll
	$(PYTHON) tools/mkso.py --so apps/libcravg_linux.dll $@

iso_root/bin/sdl2_game: apps/sdl2_game.c apps/lx_sys.h tools/mkso.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	gcc -m64 -mabi=sysv -ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -Os -Wall -Wextra -c apps/sdl2_game.c -o apps/sdl2_game.o
	ld $(APP_LDFLAGS) -o apps/sdl2_game.raw apps/sdl2_game.o
	$(PYTHON) tools/mkso.py --exe apps/sdl2_game.raw $@ --needed libSDL2-2.0.so.0 --needed libcravgmath.so

iso_root/bin/gl_ddnet_demo: apps/gl_ddnet_demo.c apps/lx_sys.h tools/mkso.py
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	gcc -m64 -mabi=sysv -ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -Os -Wall -Wextra -c apps/gl_ddnet_demo.c -o apps/gl_ddnet_demo.o
	ld $(APP_LDFLAGS) -o apps/gl_ddnet_demo.raw apps/gl_ddnet_demo.o
	$(PYTHON) tools/mkso.py --exe apps/gl_ddnet_demo.raw $@ --needed libSDL2-2.0.so.0 --needed libGL.so.1

iso_root/bin/win_hello.exe: apps/win_hello.c
	$(PYTHON) -c "import os; os.makedirs('iso_root/bin', exist_ok=True)"
	gcc -m64 -Os -nostdlib -fno-stack-protector -mno-stack-arg-probe -Wl,--dynamicbase -e win_entry apps/win_hello.c -lkernel32 -o $@

boot_iso.o: boot_iso.s ring3_asm.inc cyrfont.inc
	as $< -o $@
kernel.o: kernel.c version.h kheap.h iso9660.h cravg_abi.h elf.h ring3.h sdl2_shim.h gl_shim.h pe_loader.h capp.h audio.h acpi.h nic.h storage.h fat32.h lua.h luagfx.h gfx.h fbcon.h stas.h stas_lua_pkgs.h fs.h net.h http.h html.h crypto.h tls.h image.h cyrfont.h
	gcc $(CFLAGS) -c $< -o $@
# Lua-пакеты из stas-repo/ встраиваются в ядро для офлайн-режима (stas repo offline)
stas_lua_pkgs.h: tools/stas_embed.py $(wildcard stas-repo/*.stp)
	$(PYTHON) tools/stas_embed.py
# после правки пакетов stas: пересобрать index.txt и встроенные копии
repo:
	$(PYTHON) tools/stas_bundle.py
	$(PYTHON) tools/stas_mkrepo.py stas-repo
	$(PYTHON) tools/stas_embed.py

cravgos.elf: boot_iso.o kernel.o linker_iso.ld
	ld $(LDFLAGS) -T linker_iso.ld -o $@ boot_iso.o kernel.o
	$(PYTHON) -c "import subprocess,re; h=subprocess.check_output(['objdump','-h','$@'],text=True); m={n:int(sz,16)+int(vma,16) for n,sz,vma in re.findall(r'\.(\w+)\s+([0-9a-f]+)\s+([0-9a-f]+)',h)}; assert m['bss']<0x90000 and m['bigbss']<0x900000, f'section overflow: {m}'"
cravgos.img: cravgos.elf
	objcopy -O binary -R .bigbss -R .reloc $< $@
cravgos.iso: cravgos.img mkiso.py bootx64.efi $(NATIVE_APPS) iso_root/share/fonts.cfp iso_root/share/demo.wasm iso_root/bin/linux_hello iso_root/bin/lx_ddnet_test iso_root/lib/libcravgmath.so iso_root/lib/libcravg_linux.so iso_root/bin/sdl2_game iso_root/bin/gl_ddnet_demo iso_root/bin/win_hello.exe
	$(PYTHON) mkiso.py cravgos.img $@ bootx64.efi --tree iso_root

# Альтернатива: через GRUB (нужны grub-mkrescue, xorriso)
cravgos.bin: boot.o kernel.o linker.ld
	ld $(LDFLAGS) -T linker.ld -o $@ boot.o kernel.o
grub: cravgos.bin
	mkdir -p isodir/boot/grub && cp cravgos.bin isodir/boot/
	printf 'set timeout=0\nmenuentry "Cravgos (x86_64)" {\n  multiboot /boot/cravgos.bin\n  boot\n}\n' > isodir/boot/grub/grub.cfg
	grub-mkrescue -o cravgos-grub.iso isodir
boot.o: boot.s ring3_asm.inc
	as $< -o $@

test: $(NATIVE_APPS) cravgos.iso
	$(PYTHON) tests/run_all.py

run: cravgos.iso
	qemu-system-x86_64 -cdrom cravgos.iso

clean:
	$(PYTHON) -c "import os, glob; [os.remove(f) for p in ('*.o','*.elf','*.img','*.bin','*.efi','cravgos*.iso','sdk/*.o','apps/*.o','apps/*.raw','iso_root/bin/*.elf') for f in glob.glob(p)]"
