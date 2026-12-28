# Cravgos (CravOS) v0.20.0 (x86_64)

**Cravgos** — учебная автономная 64-битная операционная система (**x86_64 / AMD64 Long Mode**), написанная на freestanding Си/C++ и ассемблере без использования стандартной библиотеки (`libc`).

ОС поддерживает гибридную загрузку (BIOS El Torito, UEFI x86_64 GOP, GRUB Multiboot 1 & 2), занимает всего **~3.7 МиБ ОЗУ в фоне**, открывает **инсталлер на самом первом запуске** с выбором оконного менеджера (**`cravgwm`** или бесконечный холст **`cravgcanvas`** с зумом, мини-картой и мгновенным откликом мыши `200` Гц), поддерживает реальное железо (**Intel HDA/AC'97/SB16**, **e1000/e1000e/RTL8139/RTL8168-8169/VirtIO-Net**, **SATA AHCI**, **FAT32**, **ACPI `poweroff`/reboot**), **вытесняющую многопоточность Ring 3 (`PIT IRQ0`, `clone`/`futex`, `PT_TLS` TCB + canary) + 4-уровневый VMM (`mmap`) + динамический загрузчик Linux `.so` (`DT_NEEDED`/`DT_HASH` O(1)/`DT_GNU_HASH`/`R_X86_64_COPY`, `dlopen`/`dlsym`) + единый Ring 3 Linux-рантайм `/lib/libcravg_linux.so` (`libc`/`libm`/`libpthread`/`libcurl`) + `libSDL2` + программный OpenGL (`libGL.so.1`)**, защиту от падений (`CrashGuard`), запуск **настоящих немодифицированных Linux x86_64 ELF64 бинарников (`lxrun`, включая официальный `DDNet-Server` 20.3)** и **Windows PE32+ `.exe` (`winrun`)**, единую систему приложений (`CravgStore`, **WebAssembly**, **CHIP-8**), локализацию **EN / RU** и браузер **`liteweb.elf`**.

> Документация проекта разделена по тематическим файлам:
> - **История изменений**: [`CHANGELOG.md`](CHANGELOG.md) (от `0.7.0` до `0.20.0`)
> - **Архитектура системы**: [`ARCHITECTURE.md`](ARCHITECTURE.md)
> - **SDK разработчика**: [`sdk/README.md`](sdk/README.md) (C/C++, Rust `no_std`, Zig, WebAssembly `.wasm`)
> - **Версия системы**: единый источник истины в [`VERSION`](VERSION) и [`version.h`](version.h) (`CRAVGOS_VERSION` в Си и Lua)

---

## Что нового в версии 0.20.0

1. **Универсальный Ring 3 Linux x86_64 рантайм `/lib/libcravg_linux.so`** ([apps/libcravg_linux.c](apps/libcravg_linux.c)):
   - 326 экспортируемых символов (`libc.so.6`, `libm.so.6`, `libpthread.so.0`, `libcurl.so.4`, `ld-linux-x86-64.so.2`) с реальной O(1) хеш-таблицей SysV `DT_HASH`, потокобезопасным `malloc`/`mmap`, полным `stdio`/`vsnprintf`/`sscanf`, реальным `pthread_create`/`mutex`/`cond`/`sem` поверх `clone`/`futex`, аппаратной SSE2/x87 математикой `libm`, BSD-сокетами/`getaddrinfo` и прослойкой `libcurl.so.4`.
2. **Обновление загрузчика Linux ELF64 ([ring3.h](ring3.h), [ring3_asm.inc](ring3_asm.inc), [tools/mkso.py](tools/mkso.py)):**
   - Поддержка `PT_TLS` Variant II (`%fs:0`, DTV, `%fs:0x28` stack canary), `R_X86_64_COPY`, стек 512 КиБ, `/dev/null` и `/dev/urandom`, `sendmsg`/`recvmsg`/`socketpair`/`ftruncate`/`fcntl(F_GETLK)` и ещё 15 POSIX-вызовов.
3. **Запуск настоящего, немодифицированного `DDNet-Server` 20.3 (`5.25` МиБ):**
   - Официальный Linux x86_64 бинарник `/opt/ddnet/ddnet_server` + карта `dm1.map` загружаются напрямую с ISO9660 (`lxrun /opt/ddnet/ddnet_server -f /opt/ddnet/cravg_demo.cfg` или через `CravgStore`): `0` неразрешённых символов, запуск C++/Rust движка, загрузка `dm1.map`, UDP-сервер `8303` и RCON.

## Что нового в версии 0.19.0

1. **Программный OpenGL (`libGL.so.1`) и `SDL_GL_*` для Linux ELF64** ([gl_shim.h](gl_shim.h), [sdl2_shim.h](sdl2_shim.h), [ring3.h](ring3.h)):
   - Полностью целочисленный программный растеризатор Q16.16 с захватом `float`/`double` аргументов из `XMM0..XMM7` через `FXSAVE`: матрицы `glOrtho`/`glTranslatef`/`glScalef`/`glRotatef`, текстуры `glTexImage2D` (RGBA/RGB/ALPHA), альфа-блендинг `GL_BLEND`, Gouraud-заливка, `glBegin`/`glEnd`, Vertex Arrays (`glDrawArrays`/`glDrawElements`), базовые VBO, `SDL_GL_CreateContext`/`SwapWindow`/`GetProcAddress`, поддержка `DT_GNU_HASH` в линкере.
   - Живое OpenGL 2D демо в стиле DDNet **`/bin/gl_ddnet_demo`** ([apps/gl_ddnet_demo.c](apps/gl_ddnet_demo.c)): текстурированный Tee, тайлы, крюк (`GL_LINES`), `SDL_GL_GetProcAddress` и `glDrawArrays` (`lxrun /bin/gl_ddnet_demo` и в `CravgStore`).
2. **Ускорение отклика мыши (~0.1 с → <5 мс)**:
   - PS/2 частота опроса увеличена до **`200` Гц** + fast-path для байтов мыши в `key_poll()` ([kernel.c](kernel.c)).
   - Полный дренаж PS/2-буфера за один вызов в `sdl2_shim.h` + очередь событий `SDL_PollEvent` (`MOUSEMOTION`, `MOUSEBUTTONDOWN`/`UP`, `MOUSEWHEEL`, `SDL_GetRelativeMouseState`).
   - Быстрая подмена спрайта курсора `W.cur_bg` в `cravgcanvas` ([ccv-loop.lua](wm/cravgcanvas/ccv-loop.lua)) — движение мыши больше не перерисовывает весь холст.

## Что нового в версии 0.18.0

1. **Динамический загрузчик Linux ELF64 (`.so` / `dlopen`) и `SDL2` shim**:
   - **Динамический линкер** ([ring3.h](ring3.h), [tools/mkso.py](tools/mkso.py)): загрузка `.so`-библиотек с `/lib/` и `/bin/`, обработка `DT_NEEDED` + `DT_SYMTAB` + `DT_HASH` + `R_X86_64_GLOB_DAT`/`JUMP_SLOT`/`64`, плюс runtime `dlopen`/`dlsym`/`dlclose`.
   - **`libSDL2-2.0.so.0` shim** ([sdl2_shim.h](sdl2_shim.h)): 2D-рендерер, текстуры, события клавиатуры/мыши и PCM-звук поверх Intel HDA/AC'97.
   - **Живая 2D-игра `/bin/sdl2_game` + `/lib/libcravgmath.so`** ([apps/sdl2_game.c](apps/sdl2_game.c)): Breakout на динамически слинкованном Linux ELF64 (`lxrun /bin/sdl2_game` и в `CravgStore`).
2. **Второй оконный менеджер — Бесконечный Холст (`cravgcanvas`)**:
   - [wm/cravgcanvas/](wm/cravgcanvas/): бесконечная координатная сетка, зум к курсору `25%..200%` (колесо мыши / `Ctrl++`/`Ctrl+-`), панорамирование (ПКМ/СКМ/`Alt+ЛКМ`), интерактивная мини-карта, `Fit All` (`Ctrl+F`), работа со всеми приложениями на любом зуме (`wm cravgcanvas`, `wm set cravgcanvas`, переключатель в Настройках и `CravgStore`).
3. **Инсталлер на самом первом запуске ОС** ([kernel.c](kernel.c)):
   - При первом запуске автоматически открывается Arch/Void-инсталлер с выбором раскладки, логина/хоста, оконного менеджера (`cravgwm` / `cravgcanvas`), диска/fstab, профиля, темы и быстрым переходом в Live-режим по `Esc`/`Q`.

## Что нового в версии 0.17.0

1. **Вытесняющая многопоточность Ring 3 и 4-уровневый VMM (`lxrun` — основной формат Linux x86_64 ELF64)**:
   - **Планировщик потоков** ([ring3_asm.inc](ring3_asm.inc), [ring3.h](ring3.h)): переназначенный PIC 8259 + аппаратный `PIT IRQ0` (100 Гц, квант 10 мс), сохранение FPU/SSE (`FXSAVE`/`FXRSTOR`), per-thread TLS (`IA32_FS_BASE` / `arch_prctl`), `SYS_clone`, `SYS_futex`, `SYS_nanosleep`, `SYS_sched_yield`, `SYS_exit` с `CLONE_CHILD_CLEARTID`.
   - **Динамический 4-уровневый VMM**: поддержка `ET_EXEC` и `ET_DYN` (PIE) бинарников, `SYS_mmap` / `SYS_munmap` / `SYS_mremap` / `SYS_brk` до 256 МиБ, стек ABI с `argv[]` и `auxv[]` (`AT_RANDOM`).
2. **Полноценная POSIX VFS и BSD-сокеты (UDP/TCP + loopback `127.0.0.1`)**:
   - 64 файловых дескриптора (TTY, RAMFS, потоковое чтение ISO9660 без копирования в ОЗУ, каналы `pipe2`, сокеты), перечисление каталогов `getdents64`, `openat`/`fstat`/`lseek`/`readlink("/proc/self/exe")`.
   - UDP/TCP сокеты (`socket`/`bind`/`connect`/`sendto`/`recvfrom`/`poll`/`select`) с локальным loopback `127.0.0.1` и хуком на реальную сетевую карту в [net.h](net.h).
   - Встроенный многопоточный сетевой тест **`lxrun /bin/lx_ddnet_test`** ([apps/lx_ddnet_test.c](apps/lx_ddnet_test.c)): 2 рабочих потока (`clone`), 4 МиБ `mmap`, `getdents64` по ISO9660 `/bin`, UDP `127.0.0.1:8303` (`DDNET_PING`/`DDNET_PONG`) и `futex` join.
3. **Расширение Windows PE32+ (`winrun`, второстепенный формат)** ([pe_loader.h](pe_loader.h)):
   - Файловый ввод-вывод (`CreateFileA`/`ReadFile`/`CloseHandle`/`GetFileSize`/`SetFilePointer`), `VirtualAlloc`/`VirtualFree`, `QueryPerformanceCounter` и базовый `ws2_32.dll` (UDP + loopback).

## Что нового в версии 0.16.0

1. **Исправлено колесо прокрутки PS/2-мыши** ([kernel.c](kernel.c)): корректная обработка знакового 8-битного байта колеса (`0xFF` = вверх, `0x01` = вниз) и правильное направление прокрутки во всех CLI, WM и нативных приложениях.
2. **Изоляция, Ring 3, VMM и фундамент совместимости (Linux ELF + мини-Wine)**:
   - **`CrashGuard`** ([ring3_asm.inc](ring3_asm.inc), [elf.h](elf.h), [luagfx.h](luagfx.h)): исключения внутри приложений перехватываются без падения ОС/WM (тест: `appcrash`).
   - **Ring 3 + VMM + `syscall`/`sysret`** ([ring3.h](ring3.h)): GDT User segments + 64-битный TSS + изолированные таблицы страниц `PML4` + Linux x86_64 syscalls (`lxrun /bin/linux_hello`).
   - **Загрузчик Windows PE32+ `.exe` (мини-Wine)** ([pe_loader.h](pe_loader.h)): релокации `DIR64`, разрешение IAT (`kernel32.dll`/`msvcrt.dll`) и запуск настоящих Windows x86_64 `.exe` (`winrun /bin/win_hello.exe`).
3. **Новые игры на движке `glyphe`** (целочисленная Lua, нативные окна `cravgwm`, доступны в `CravgStore` и терминале):
   - **`nightshift`** — Hotline Miami ASCII-экшен (3 этажа, оружие, броски, комбо, двери, ИИ).
   - **`blockfire`** — 8-направленный городской шутер (карта 148×55, 40 врагов, аптечки и тройной выстрел).

## Что нового в версии 0.15.0

1. **Единая система приложений и `CravgStore`**:
   - Формат бинарных пакетов **`CAPP1` (`.capp`)**, манифесты `app.ini`, единый реестр и ассоциации файлов ([capp.h](capp.h)).
   - Графический магазин приложений **`CravgStore`** (`/bin/cravgstore.elf`) поверх `stas` — без отдельного сервера, с категориями, поиском и кнопками `Install / Open / Remove`.
2. **Фундамент для эмуляторов и других языков программирования**:
   - **`cravg_abi v2`**: микросекундный таймер `now_us()`, реальная матрица нажатых клавиш `key_down()`, потоковый PCM-буфер `audio_stream_push()`, уведомления `notify()`.
   - Общий UI-тулкит [sdk/cravg_ui.h](sdk/cravg_ui.h) и шаблоны SDK для **C**, **Rust (`no_std`)** и **Zig**.
   - **Безопасная песочница WebAssembly 1.0 MVP** (`/bin/cravgwasm.elf` + `/share/demo.wasm`, команда `wasm`).
   - **Эмулятор CHIP-8** (`/bin/cravgemu.elf`) с 60 Гц таймером, PCM-звуком и 3 встроенными играми (*Pong*, *Breakout*, *Demo*).
3. **Локализация интерфейса `EN / RU`**:
   - Встроенный UTF-8→CP866 рендеринг кириллицы в `gx_text()`, команда `locale [en|ru]` и живой переключатель `EN / RU` в `cravgconf`, `CravgStore` и на панели `cravgbar`.

## Что нового в версии 0.14.0

1. **Поддержка реального железа**:
   - **Сетевые карты ([nic.h](nic.h)):** автоопределение **Intel e1000 / e1000e**, **Realtek RTL8139**, **Realtek RTL8168 / 8169 / 8111 / 8125** и **VirtIO-Net**.
   - **Звук ([audio.h](audio.h)):** добавлен драйвер **Intel HD Audio (HDA)** с автообнаружением DAC/Pin Complex и `EAPD` (приоритет: HDA → AC'97 → SB16 → PC Speaker).
   - **ACPI ([acpi.h](acpi.h)):** аппаратное выключение **`poweroff` / `shutdown`** (парсинг `RSDP`/`FADT`/`DSDT _S5_` + fallback порты) и перезагрузка через ACPI Reset / PCI `0xCF9`.
   - Команда **`hwinfo`** и расширенный `lspci` (USB xHCI/EHCI/OHCI/UHCI, NVMe, SATA/AHCI, HDA, NIC), защита PS/2 мыши от рассинхронизации.
2. **QoL и исправления**:
   - Исправлен показ **`intro.cva`** в `CravgMedia` (полноценный RLE-декодер `CVA1` + звук).
   - **Тайлинг окон (Aero Snap):** `Super+Left`, `Super+Right`, `Super+Up`, `Super+Down`.
   - **Скриншоты рабочего стола:** `Super+S`, пункт в меню или `shot` в терминале → `/home/shot_HHMMSS.bmp`.
   - В `cravgbar`: часы справа, кнопка питания **`Pwr`**, регулировка громкости колесом мыши по `V80`.

## Что нового в версии 0.13.0

1. **Оптимизация до ~3.5 МиБ ОЗУ в фоне и безлимитные файлы (`CravgFS v3`)**:
   - Полностью снят старый лимит 8192 байт на размер файла — RAMFS динамически использует `kheap` (256 узлов, имена до 47 символов).
   - Крупные статические буферы (`fsdata`, буферы декодеров `image.h`, резервные арены) перенесены в ленивую динамическую память: след ядра упал с ~8.2 МиБ до **~3.5 МиБ**.
   - Добавлен драйвер **SATA AHCI (DMA)** и чтение/запись **FAT32** (`fatls`, `fatget`, `fatput`, `/mnt/fat`).
2. **HTTP `gzip`, загрузки до 16 МиБ, закладки, поиск и RU/EN раскладка**:
   - Автоматическая распаковка `Content-Encoding: gzip` в `http.h` ускоряет загрузку крупных сайтов в 4–5 раз.
   - В `liteweb.elf` реализовано полноценное скачивание фото, аудио, видео и пакетов в `/downloads/` с кнопками открытия в `CravgView`/`CravgMedia`, правый клик для сохранения картинок, менеджер загрузок (`about:downloads`), закладки (`*`, `Ctrl+D`, `about:bookmarks`), поиск (`Ctrl+F`), поддержка **WebP** и русский UTF-8 ввод (`Alt+Shift`).
3. **Нативные медиа-приложения и системный трей `cravgbar`**:
   - **`/bin/cravgview.elf`** — просмотрщик **WebP / PNG / JPEG / GIF / BMP** с масштабированием, галереей `/downloads/` и установкой на обои.
   - **`/bin/cravgmedia.elf`** — плеер **MP3 / OGG Vorbis / MPEG-1 Video + MP2 / WAV / CVA1** с плейлистом, осциллографом и управлением громкостью.
   - В **`cravgbar`** добавлен системный трей: **RAM**, **NET**, **Громкость** и переключатель **RU/EN**.

## Что нового в версии 0.12.0

1. **Нативный веб-браузер на базе `litehtml 0.10` + `gumbo` (`/bin/liteweb.elf`)**:
   - Полноценный парсер HTML5 (`gumbo`) и движок раскладки **CSS3** (`display: flex`, таблицы, отступы, границы, градиенты, внешние `.css` таблицы стилей).
   - Сглаженные пропорциональные UTF-8 шрифты (`/share/fonts.cfp`, 13 начертаний 12–32 px, полная Кириллица + Латиница).
   - Интерактивные HTML-формы (`<input>`, `<button>`, `<form>` — работает поиск в Википедии), кэш картинок (PNG/JPEG/GIF/BMP), динамический буфер HTTP/HTTPS до **1 МиБ** в `kheap`, загрузка файлов в `/downloads/`, локальные страницы `about:start`, `about:demo`, `iso://` и `file://`.
   - Запуск в `cravgwm`: кнопка **LiteWeb** на панели, `Super+B`, `LiteWeb Browser` в `cravgrun`, или команда `liteweb [url]` / `browser` в `cravgterm`.

## Что нового в версии 0.11.0

1. **Платформа нативных C/C++ ELF64-приложений (подготовка к браузеру `litehtml` в 0.12.0)**:
   - Включён **SSE/SSE2** (`cpu_enable_sse`) для поддержки `float`/`double` и C++-кода.
   - Добавлена динамическая куча **`kheap`** (`8–48 МиБ` в верхней ОЗУ, `kmalloc`/`calloc`/`realloc`/`free`/`kmalloc_aligned`) и команда `heap`.
   - Добавлен драйвер **ATAPI CD-ROM** + парсер **ISO9660** (`iso9660.h`) и упаковка каталога `--tree iso_root` в `mkiso.py` — теперь файлы и бинарники любого размера (> 8 КБ) читаются прямо с ISO (`isols`, `isocat`).
   - Реализован загрузчик релоцируемых **ELF64** (`elf.h`, `ET_DYN` с `R_X86_64_RELATIVE`), единый системный **ABI v1** (`cravg_abi.h`), кроссплатформенный упаковщик `tools/mkelf.py` и минимальный C++ SDK (`sdk/cravg_sdk.h`, `sdk/cravg_rt.cpp`).
   - Добавлены нативные C++ ELF64-приложения `/bin/demo.elf` (`apps/cravgdemo.cpp`) и `/bin/hello.elf` (`apps/hello.cpp`), консольная команда `exec` и оконный хост `cravgnative` в `cravgwm` (`demo`, `hello`, `native`).

1. **Модульная архитектура, единая версия и отдельный `CHANGELOG.md`**:
   - Версия `0.10.0` задана централизованно в `VERSION` и `version.h` (`CRAVGOS_VERSION`, глобальная переменная `cravgos_version`, Lua-глобал `CRAVGOS_VERSION` и `os.version()`).
   - Подсистема дисков ATA/CravgFS/fstab вынесена из `kernel.c` в `storage.h`, а аудио-стек — в `audio.h`.
   - Подробное описание изменений перенесено в [`CHANGELOG.md`](CHANGELOG.md), описание устройства ОС — в [`ARCHITECTURE.md`](ARCHITECTURE.md).

2. **Звуковая подсистема (`audio.h`) и медиаплеер `cravgplay`**:
   - Драйверы звука с автоматическим определением оборудования: **Intel AC'97** (PCI DMA 48 кГц стерео), **Sound Blaster 16** (ISA DSP) и резервный генератор **PC Speaker** (PIT).
   - Декодер **RIFF/WAVE PCM** (8/16-бит моно/стерео с ресэмплингом до 48 кГц), контейнер видео+аудио **`CVA1`** (`.cva` с RLE-кадрами и синхронизированным аудио), встроенные демо `/home/chime.wav` и `/home/intro.cva`.
   - Команды терминала `audioinfo`, `play`, `beep` и оконный аудио/видеоплеер **`cravgplay`** в `cravgwm`.

3. **Загрузки из браузера, фото и установка пакетов (`cravgweb`)**:
   - Просмотр и сохранение загруженных файлов и изображений (`.png`/`.jpg`/`.gif`/`.bmp` с экспортом в 16-цветный `.bmp`) в `/downloads/`.
   - Возможность в один клик открыть фото в `cravgpaint`, установить на обои, воспроизвести скачанный медиафайл в `cravgplay` или установить пакетный файл `.stp` (включая связки > 8192 байт) напрямую через `stas`.

4. **Инсталлятор ОС в стиле Arch / Void Linux (`fstab`, `/mnt`, `cravginst`)**:
   - Реализованы команды `lsblk`, `mount` (`mount -a`), `umount`, `mkfs`, таблица монтирования `/etc/fstab` и каталог `/mnt`.
   - Интерактивный TUI-инсталлятор `installer` и графический установщик **`cravginst`** в `cravgwm` для разметки ATA-диска (`/dev/ata0`), настройки пользователя, хоста, раскладки, профиля пакетов, темы и автозагрузки (`wmboot`/`textboot`).

Полный список изменений всех версий доступен в [`CHANGELOG.md`](CHANGELOG.md).

---

## Ключевые возможности

### 1. Загрузка и архитектура
* **Собственный BIOS-загрузчик (`boot_iso.s`)**: Real Mode (0x7C00) -> Protected Mode -> Long Mode (IA-32e) -> PML4 Huge Pages (2 МБ) -> GDT64. Поддерживает переключение VBE через флаг CMOS `wmboot`.
* **UEFI-загрузчик (`boot_efi.c` / `bootx64.efi`)**: 64-битное приложение UEFI с инициализацией GOP.
* **GRUB Multiboot 1 & 2 (`boot.s`, `linker.ld`)**: бинарный образ `cravgos.bin` для загрузки через современные мультизагрузчики.
* **Гибридный ISO (`mkiso.py`)**: образ с двойной загрузкой (BIOS + UEFI El Torito) без внешних утилит.
* **64-битная обработка исключений (IDT)**: перехват 32 векторов с дампом всех 64-битных регистров `RAX..R15`, `RIP`, `RSP`, `RFLAGS` без вызова Triple Fault.
* **Энергонезависимое хранилище (`storage.h`)**: драйвер первичного контроллера ATA IDE (PIO 28-bit LBA), формат CravgFS v2 (128 файлов по 8192 байта) с автомиграцией v1, таблица `/etc/fstab`, команды `lsblk`, `mount`, `umount`, `mkfs` и инсталлятор `installer`.

### 2. Экран, звук и графические окружения
* **VGA 80x25** и **VBE Linear Framebuffer 1024x768x32** (`gfx.h` + `fbcon.h`).
* **Оконный менеджер `cravgwm`**: композитор `cravgcomp`, панель `cravgbar`, обои `cravgbg`, лаунчер `cravgrun`, терминал `cravgterm`, менеджер файлов `cravgfm`, редактор `cravgedit`, рисование `cravgpaint`, браузер `cravgweb`, плеер `cravgplay`, установщик `cravginst`, диспетчер задач `cravgtask` и настройки `cravgconf`.
* **Аудиосистема (`audio.h`)**: AC'97 PCI DMA (48 кГц стерео), Sound Blaster 16 ISA, PC Speaker PIT; WAV PCM, `CVA1` видео+аудио.
* **Цветовые схемы**: 8 встроенных тем (`dark`, `norton`, `retro`, `amber`, `light`, `tokyo`, `colorblind`, `solarized`).

### 3. Ввод-вывод и сеть
* **Клавиатура PS/2** (RU/EN по `Alt+Shift`, `Ctrl+Shift`, `F12`) и **мышь PS/2** (IntelliMouse, защита от рассинхронизации).
* **Сетевой стек (`net.h`, `crypto.h`, `tls.h`, `http.h`)**: Intel e1000, TCP/IP, DHCP, DNS/DoH, TLS 1.2 (ECDHE X25519/P-256 + AES-128-GCM), HTTP/1.0, менеджер Wi-Fi (`netmgr`, `wifi`).

### 4. Встроенный язык Lua и пакетный менеджер `stas`
* **Интерпретатор Lua 5.3-like (`lua.h`, `luagfx.h`)**: побитовые операторы, куча 2,5 МиБ, модули `string`, `table`, `math`, `os`, `term`, `fs`, `gfx`, `web`, `audio`.
* **Пакеты `stas` (`stas.h`)**: связки `--stas-bundle`, зависимости `--needs`, установка `cravgwm` одной командой, офлайн-каталог `stas_lua_pkgs.h`, установка локальных `.stp` пакетов (`stas_install_raw`).

### 5. Основные команды системы
* **Системные и диски**: `ver`, `about`, `help`, `setup`, `installer`, `user`, `hostname`, `lsblk`, `mount`, `umount`, `mkfs`, `save`, `free`, `fastfetch`, `beep`, `audioinfo`, `play`.
* **Графика и WM**: `wmboot`, `textboot`, `wm`, `gfxinfo`, `gui`, `theme`.
* **Скриптинг и пакеты**: `lua [файл/код]`, `stas update/list/info/install/remove/run/repo`.
* **Файлы и сеть**: `ls`, `cd`, `pwd`, `mkdir`, `touch`, `cat`, `rm`, `cp`, `mv`, `tree`, `df`, `write`, `append`, `fm`, `edit`, `ifconfig`, `dhcp`, `dns`, `ping`, `nslookup`, `curl`, `arp`, `lspci`, `netdiag`, `netmgr`, `wifi`, `web`.

---

## Структура репозитория

```
cravgos/
├── ARCHITECTURE.md      # Подробная архитектура ОС v0.10.0
├── CHANGELOG.md         # Полная история изменений по версиям
├── VERSION              # Единый номер версии (0.10.0)
├── version.h            # Макросы и глобальные строки версии для C
├── audio.h              # Аудиодрайверы (AC'97, SB16, PIT), WAV и CVA1 видео+аудио
├── storage.h            # Драйвер ATA PIO, CravgFS v2, /etc/fstab, /mnt, инсталлятор
├── boot.s               # Загрузчик GRUB Multiboot 1 & 2 (32-bit -> 64-bit Long Mode)
├── boot_efi.c           # Приложение UEFI x86_64 GOP (BOOTX64.EFI)
├── boot_iso.s           # BIOS-загрузчик с поддержкой VBE 1024x768x32 и VGA 80x25
├── crypto.h             # Криптография (SHA-256, AES-GCM, X25519, P-256)
├── cyrfont.h            # Растровый шрифт кириллицы 8x16 (CP866)
├── fbcon.h              # Эмуляция текстовой консоли поверх графического фреймбуфера
├── fs.h                 # Файловая система RAMFS (128 файлов по 8192 байта)
├── gfx.h                # 2D графическая подсистема, поверхности, примитивы, BMP
├── html.h               # Парсер и рендерер HTML, перекодировщик текста
├── http.h               # Клиент HTTP/1.0, Chunked, NAT mapping, DoH
├── image.h              # Декодеры PNG, JPEG, GIF и дизеринг под 16 цветов VGA
├── kernel.c             # 64-битное ядро, CLI, классический GUI, VBE и обработчики
├── linker.ld            # Скрипт линковки для GRUB Multiboot
├── linker_iso.ld        # Скрипт линковки гибридного ISO
├── lua.h                # Встроенный интерпретатор Lua 5.3-like с побитовыми операторами
├── luagfx.h             # Биндинги gfx.*, web.*, audio.*, os.* для Lua
├── Makefile             # Сборка проекта и запуск тестов
├── mkiso.py             # Сборщик гибридного ISO (BIOS El Torito + UEFI)
├── net.h                # Сетевой стек: ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP
├── README.md            # Основное описание системы Cravgos
├── stas.h               # Пакетный менеджер stas (связки --stas-bundle, зависимости)
├── stas_lua_pkgs.h      # Встроенные копии Lua-пакетов для офлайн-режима
├── stas-repo/           # Репозиторий пакетов (.stp) и index.txt
├── tests/               # Модульные тесты (test_fs, test_net, test_lua, test_gfx, test_wm)
├── tls.h                # Клиент TLS 1.2
├── tools/               # Скрипты сборки (gen_cyr_font, stas_bundle, stas_embed, stas_mkrepo)
└── wm/                  # Исходные коды оконного окружения cravgwm (Lua)
    ├── cravgbar/        # Панель задач (аналог tint2)
    ├── cravgbg/         # Обои и градиенты рабочего стола (аналог feh)
    ├── cravgconf/       # Центр настроек и редактирования /etc/cravgwm/*.xml
    ├── cravgedit/       # Многострочный GUI-редактор текста
    ├── cravgfm/         # Файловый менеджер (аналог pcmanfm)
    ├── cravginst/       # Графический инсталлятор ОС в стиле Arch / Void Linux
    ├── cravgpaint/      # 16-цветный индексированный BMP-редактор
    ├── cravgplay/       # Аудио и видеоплеер (WAV / CVA)
    ├── cravgrun/        # Меню быстрого запуска приложений (аналог rofi)
    ├── cravgtask/       # Диспетчер задач и профайлер памяти/кадров
    ├── cravgterm/       # Графический эмулятор терминала (включая TTY-приложения внутри WM)
    ├── cravgweb/        # Графический веб-браузер с загрузками и установкой .stp
    ├── cravgwm/         # Оконный менеджер и композитор cravgcomp
    └── cwm-doc/         # Документация по настройке окружения
```

---

## Сборка и запуск

### Требования
- `gcc` (64-битный MinGW-w64 на Windows или системный gcc на Linux с `-m64`)
- `binutils` (`as`, `ld`, `objcopy`)
- `python` 3.x

### Команды сборки
```bash
# Сборка всех целей (bootx64.efi, cravgos.iso, cravgos.bin)
make

# Сборка репозитория пакетов stas и офлайн-модулей
make repo

# Запуск кроссплатформенных модульных тестов
make test

# Очистка артефактов сборки
make clean
```

### Запуск в VirtualBox
1. **Параметры виртуальной машины**:
   - **Тип ОС**: `Other / Unknown (64-bit)`.
   - **Память**: 128–256 МБ RAM (рекомендуется 256 МБ для VBE буфера, кучи Lua и аудио).
   - **Видеопамять**: 32–64 МБ.
   - **Аудио**: `ICH AC97` (также поддерживается `Sound Blaster 16`).
   - **Сеть**: `NAT`, тип адаптера: `Intel PRO/1000 MT Desktop (82540EM)`.
   - **Контроллер IDE**: виртуальный диск (ATA Primary Master) для CravgFS v2 / `installer` / `/mnt`.
2. **Запуск и использование**:
   - Подключить `cravgos.iso` к приводу виртуального диска и включить виртуальную машину.
   - Система загрузится в текстовом режиме VGA 80x25.
   - Для установки и запуска оконного окружения `cravgwm`:
     ```bash
     stas update
     stas install cravgwm
     wmboot
     wm
     ```
   - Для возврата в текстовый режим выполните `textboot`.
