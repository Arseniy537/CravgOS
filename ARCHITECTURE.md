# Архитектура Cravgos 0.20.0 (`x86_64`)

## 1. Загрузка и карта памяти

ОС загружается в 64-битном **Long Mode (x86_64)** с включённым **SSE/SSE2** (`cpu_enable_sse` в `kmain`):
- **`boot_iso.s`** (BIOS El Torito + VBE `1024x768x32` по CMOS-флагу `0x7D == 'W'`), **`boot.s`** (GRUB Multiboot), **`boot_efi.c`** (UEFI `x86_64` GOP).
- Таблицы страниц (`0x1000..0x6FFF`) отображают первые **4 ГиБ** тождественно (2 МБ Huge Pages).

### Распределение ОЗУ
| Диапазон | Назначение | Примечание |
|---|---|---|
| `0x00007C00 .. < 0x90000` | Код, `.rodata`, `.data`, `.bss` ядра | Контролируется в `Makefile` |
| `0x00100000 .. < 0x900000` | `.bigbss` (`XBSS`) | Компактные буферы (~3.05 MiB): TCP/HTTP/HTML, аудио DMA BDL/PCM, минимальный fallback `kheap`/`lua` (итоговый след ОС ~3.5 MiB) |
| `0x00900000 .. 0x980000` | Стек ядра (`%rsp`) | 512 КБ вниз |
| `0x01000000+` (`16 MiB+`) | Динамические верхние арены (`ram_arenas_calc`) | `lua_heap` (8–16 МБ) × 3, медиабуфер (`1–4 МБ`), нативная куча `kheap` для RAMFS, VMM и ELF64-модулей (`8–256 МБ`), арена поверхностей `gfx` (`11–96 МБ`) |

---

## 2. Модули ядра (header-only подсистемы + `kernel.c`)

| Файл | Ответственность |
|---|---|
| [version.h](version.h) | Единый источник версии (`CRAVGOS_VERSION`, `CRAVGOS_FULL_NAME`, `CRAVGOS_USER_AGENT`) |
| [kheap.h](kheap.h) | Динамическая куча (`kmalloc`/`kcalloc`/`krealloc`/`kfree`/`kmalloc_aligned`) с объединением блоков |
| [iso9660.h](iso9660.h) | Драйвер ATAPI CD-ROM (PIO `READ(12)`) и парсер ISO9660 для чтения файлов > 8192 Б (`/bin/*.elf`, `/share/*`) |
| [cravg_abi.h](cravg_abi.h), [elf.h](elf.h), [capp.h](capp.h) | ABI v2 (`now_us`, `key_down`, PCM-стрим, уведомления, локаль), загрузчик ELF64 (`ET_DYN`), единая система приложений `.capp` (`CAPP1`), реестр и ассоциации файлов |
| [ring3.h](ring3.h), [sdl2_shim.h](sdl2_shim.h), [gl_shim.h](gl_shim.h), [ring3_asm.inc](ring3_asm.inc), [pe_loader.h](pe_loader.h), [apps/libcravg_linux.c](apps/libcravg_linux.c) | Защита от падений (`CrashGuard`), 64-битный Ring 3 (`PIT IRQ0` 100 Гц + `FXSAVE` + `PT_TLS` TCB/canary), 4-уровневый VMM (`mmap`/`brk`), динамический загрузчик `.so` (`DT_NEEDED`, O(1) `DT_HASH`, `DT_GNU_HASH`, `R_X86_64_COPY`, `dlopen`/`dlsym`), единый Ring 3 Linux-рантайм `/lib/libcravg_linux.so` (`libc`/`libm`/`libpthread`/`libcurl`), `libSDL2-2.0.so.0` + программный OpenGL (`libGL.so.1`), POSIX VFS (`/dev/null`, `/dev/urandom`, ISO9660, BSD-сокеты, `lxrun` с поддержкой реального `DDNet-Server` 20.3) и Windows PE32+ мини-Wine (`winrun`) |
| [sdk/](sdk/), [apps/](apps/), [third_party/litehtml/](third_party/litehtml/) | UI-тулкит `cravg_ui.h`, многоязычный SDK (C/C++, Rust, Zig, WASM) и нативные ELF64-приложения (`liteweb.elf`, `cravgstore.elf`, `cravgview.elf`, `cravgmedia.elf`, `cravgemu.elf`, `cravgwasm.elf`) |
| [kernel.c](kernel.c) | Точка входа `kmain()`, прерывания/IDT, клавиатура/мышь, PCI, шелл, команды, классический `gui` и клей между подсистемами |
| [fs.h](fs.h) | Динамическая иерархическая RAMFS в `kheap` (`256` узлов, имена до 47 символов, **безлимитный размер файлов**) |
| [storage.h](storage.h), [fat32.h](fat32.h) | ATA PIO (Master/Slave), PCI SATA **AHCI DMA**, `CravgFS v3` (с миграцией v2), чтение/запись **FAT32** (`/mnt/fat`, `fatls`/`fatget`/`fatput`), `/etc/fstab` и инсталлятор |
| [audio.h](audio.h) | Драйверы звука (**Intel HD Audio HDA**, Intel AC'97, Sound Blaster 16, PC Speaker PIT), программный PCM-микшер 48 кГц, декодер WAV, проигрыватель видео/аудио `.cva` |
| [acpi.h](acpi.h), [nic.h](nic.h) | ACPI (`RSDP`/`RSDT`/`XSDT`/`FADT`/`DSDT _S5_`, `poweroff`, `0xCF9`/ACPI reboot) и мульти-драйвер Ethernet (**Intel e1000/e1000e**, **Realtek RTL8139**, **RTL8168/8169/8111**, **VirtIO-Net**) |
| [net.h](net.h), [crypto.h](crypto.h), [tls.h](tls.h) | Ethernet e1000, ARP, IPv4, UDP/DHCP/DNS, TCP, SHA-256/HMAC/AES-GCM/X25519, TLS 1.2 |
| [http.h](http.h), [html.h](html.h), [image.h](image.h) | HTTP/1.0 + HTTPS + редиректы + бинарные загрузки, HTML-рендерер, потоковые декодеры PNG/JPEG/GIF + экспорт BMP |
| [gfx.h](gfx.h), [fbcon.h](fbcon.h), [luagfx.h](luagfx.h) | Композитные поверхности ARGB, консоль поверх фреймбуфера (`fbcon`), мосты Lua `gfx.*`, `web.*`, `audio.*`, `os.*` |
| [lua.h](lua.h) | Встроенный 64-битный целочисленный интерпретатор Lua с mark-sweep GC и динамической ареной |
| [stas.h](stas.h), [stas_lua_pkgs.h](stas_lua_pkgs.h) | Пакетный менеджер `stas`, проверка SHA-256, связки `--stas-bundle`, разрешение `--needs`, сжатые LZSS оффлайн-пакеты |

---

## 3. Оконное окружение `cravgwm` (`wm/`)

Пакеты в `wm/<pkg>/*.lua` собираются скриптом [tools/stas_bundle.py](tools/stas_bundle.py) в связки `stas-repo/<pkg>.stp` (каждый файл `<= 8192` байт для RAMFS):
- **База:** `cravgwm` (ядро WM из 14 модулей), `cravgbar` (панель), `cravgbg` (обои), `cravgrun` (лаунчер), `cravgterm` (терминал).
- **Приложения:** `cravgfm` (файлы), `cravgedit` (редактор), `cravgpaint` (BMP Paint), `cravgweb` (браузер с загрузкой/установкой файлов и фото), `cravgplay` (аудио/видео плеер), `cravginst` (графический Arch/Void инсталлятор), `cravgtask` (диспетчер задач и спайков), `cravgconf` (настройки), `cwm-doc` (справка).
- **Игры/движки:** `glyphe`, `kvak`, `luaide`, `tetris`, `calendar`, и консольные утилиты `stas`.
