# Архитектура Cravgos 0.12.0 (`x86_64`)

## 1. Загрузка и карта памяти

ОС загружается в 64-битном **Long Mode (x86_64)** с включённым **SSE/SSE2** (`cpu_enable_sse` в `kmain`):
- **`boot_iso.s`** (BIOS El Torito + VBE `1024x768x32` по CMOS-флагу `0x7D == 'W'`), **`boot.s`** (GRUB Multiboot), **`boot_efi.c`** (UEFI `x86_64` GOP).
- Таблицы страниц (`0x1000..0x6FFF`) отображают первые **4 ГиБ** тождественно (2 МБ Huge Pages).

### Распределение ОЗУ
| Диапазон | Назначение | Примечание |
|---|---|---|
| `0x00007C00 .. < 0x90000` | Код, `.rodata`, `.data`, `.bss` ядра | Контролируется в `Makefile` |
| `0x00100000 .. < 0x900000` | `.bigbss` (`XBSS`) | FS RAMFS, TCP/HTTP/HTML, аудио DMA BDL/PCM, декодеры изображений, fallback `kheap` |
| `0x00900000 .. 0x980000` | Стек ядра (`%rsp`) | 512 КБ вниз |
| `0x01000000+` (`16 MiB+`) | Динамические верхние арены (`ram_arenas_calc`) | `lua_heap` (8–16 МБ) × 3, медиабуфер (`1–2 МБ`), нативная куча `kheap` и ELF64-модули (`8–48 МБ`), арена поверхностей `gfx` (`11–96 МБ`) |

---

## 2. Модули ядра (header-only подсистемы + `kernel.c`)

| Файл | Ответственность |
|---|---|
| [version.h](version.h) | Единый источник версии (`CRAVGOS_VERSION`, `CRAVGOS_FULL_NAME`, `CRAVGOS_USER_AGENT`) |
| [kheap.h](kheap.h) | Динамическая куча (`kmalloc`/`kcalloc`/`krealloc`/`kfree`/`kmalloc_aligned`) с объединением блоков |
| [iso9660.h](iso9660.h) | Драйвер ATAPI CD-ROM (PIO `READ(12)`) и парсер ISO9660 для чтения файлов > 8192 Б (`/bin/*.elf`, `/share/*`) |
| [cravg_abi.h](cravg_abi.h), [elf.h](elf.h) | ABI v1 (`struct cravg_api`, `struct cravg_app_desc`) и загрузчик релоцируемых ELF64 (`ET_DYN` / `ET_EXEC`) |
| [sdk/](sdk/), [apps/](apps/), [third_party/litehtml/](third_party/litehtml/) | Минимальный C/C++17 STL runtime (`new`/`delete`, RB-tree/list, SSE2 math), шрифтовой пакет `fonts.cfp` и нативные ELF64-приложения (`/bin/liteweb.elf` на `litehtml 0.10`, `/bin/demo.elf`, `/bin/hello.elf`) |
| [kernel.c](kernel.c) | Точка входа `kmain()`, прерывания/IDT, клавиатура/мышь, PCI, шелл, команды, классический `gui` и клей между подсистемами |
| [fs.h](fs.h) | Иерархическая RAMFS (`128` узлов x `8192` байт) |
| [storage.h](storage.h) | ATA PIO драйвер, суперблок `CravgFS v2`, `/etc/fstab`, таблица монтирования `/mnt`, `lsblk`/`mount`/`umount`/`mkfs`, пошаговый TUI-инсталлятор (Void/Arch стиль) |
| [audio.h](audio.h) | Драйверы звука (Intel AC'97 PCI DMA, Sound Blaster 16 ISA, PC Speaker PIT), программный PCM-микшер 48 кГц, декодер WAV, проигрыватель видео/аудио `.cva` и генератор демо-клипов |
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
