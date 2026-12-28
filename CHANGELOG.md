# Changelog Cravgos

Все заметные изменения проекта документируются в этом файле.
Единая версия системы задаётся в [version.h](version.h) и [VERSION](VERSION) (глобально доступна в C как `CRAVGOS_VERSION` / `cravgos_version` и в Lua как `CRAVGOS_VERSION` / `os.version()`).

---

## [0.20.0] — 2026-12-28

### Универсальный Ring 3 Linux x86_64 рантайм (`/lib/libcravg_linux.so`) и запуск настоящего `DDNet-Server` 20.3
- **Единый Ring 3 рантайм `/lib/libcravg_linux.so` ([apps/libcravg_linux.c](apps/libcravg_linux.c), [apps/lx_rt_sys.h](apps/lx_rt_sys.h), [apps/lx_rt_math.h](apps/lx_rt_math.h), [apps/lx_rt_stdio.h](apps/lx_rt_stdio.h), [apps/lx_rt_pthread.h](apps/lx_rt_pthread.h)):** чистая 64-битная LP64 SysV ABI shared-библиотека (326 экспортируемых символов с аппаратной SSE2/x87 математикой, 0 байт в ядерном `.bss`), закрывающая зависимости `libc.so.6`, `libm.so.6`, `libpthread.so.0`, `libcurl.so.4` и `ld-linux-x86-64.so.2`:
  - `__libc_start_main` (запуск `.init_array` конструкторов C++ / `main` / `__cxa_atexit` / `environ` / `getauxval`), потокобезопасный `malloc`/`calloc`/`realloc`/`free`/`posix_memalign` поверх `mmap`.
  - Полные `FILE*` (`stdin`/`stdout`/`stderr`, `fopen64`/`fread`/`fwrite`/`fseeko64`/`ftello64`/`vsnprintf`/`fprintf`/`__isoc99_sscanf`), `opendir`/`readdir64`/`__xstat64`/`__fxstat64`/`__lxstat64`/`__fxstatat64`.
  - Настоящие `pthread_create`/`join`/`detach`/`mutex`/`cond`/`once`/`key`/`getattr_np` + `sem_*` поверх `SYS_clone` + `SYS_futex` + per-thread TLS/TCB.
  - Полная аппаратная `libm` (`sin`/`cos`/`tan`/`asin`/`acos`/`atan`/`atan2`/`sincosf`/`sinh`/`cosh`/`tanh`/`exp`/`log`/`log2`/`log10`/`pow`), `ctype`/`locale`/`wchar`/`iconv`/`qsort`, BSD-сокеты + `getaddrinfo`/`inet_pton` и прослойка `libcurl.so.4` (22 функции).
- **Обновление динамического загрузчика ELF64 и ядра Ring 3 ([ring3.h](ring3.h), [ring3_asm.inc](ring3_asm.inc), [tools/mkso.py](tools/mkso.py), [iso9660.h](iso9660.h)):**
  - `PT_TLS` Variant II x86_64 TLS + glibc TCB (`%fs:0` self-ptr, DTV, `%fs:0x28` stack canary, сохранение `IA32_FS_BASE` в `ring3_enter` после сброса `%fs`, запрос `arch_prctl(0x2001)` для дочерних потоков `pthread_create`).
  - Поддержка `R_X86_64_COPY` (для `stdout`), реальная хеш-таблица `DT_HASH` (`nbucket=257`, O(1) поиск символов), автоподгрузка `/lib/libcravg_linux.so`, стек Ring 3 увеличен до `512` КиБ (`R3_STACK_PAGES=128`), `R3_MAX_SO=24`, 16-байтное выравнивание `pr->threads` для `FXSAVE`.
  - Устройства `/dev/null` и `/dev/urandom`, системные вызовы `listen`/`accept`/`accept4`/`sendmsg`/`recvmsg`/`socketpair`/`flock`/`fsync`/`fdatasync`/`ftruncate`/`chmod`/`chown`/`prctl`/`utimensat`/`fallocate`/`kill`/`tgkill`/`setsid`/`setpgid`, `fcntl(F_GETLK -> F_UNLCK)` для SQLite3, дренаж клавиатуры для мгновенного `Ctrl+C`, нормализация `-`/`_` в `iso9660.h`, кавычки и вывод `cr2`/`ret0` в `lxrun`.
- **Настоящий немодифицированный `DDNet-Server` 20.3 (`/opt/ddnet/ddnet_server`, [capp.h](capp.h)):** официальный 5.25 МиБ Linux x86_64 бинарник DDNet 20.3 (`dm1.map`, `storage.cfg`, `cravg_demo.cfg`) запускается напрямую без перекомпиляции (`lxrun /opt/ddnet/ddnet_server -f /opt/ddnet/cravg_demo.cfg` или из `CravgStore`), инициализирует C++/Rust движок, потоки, `dm1.map`, UDP-сервер `8303` и RCON с `0` неразрешённых символов.

---

## [0.19.0] — 2026-12-27

### Программный OpenGL (`libGL.so.1`) и `SDL_GL_*` для Linux x86_64 ELF64
- **OpenGL Software Rasterizer ([gl_shim.h](gl_shim.h), [ring3.h](ring3.h)):** чистая 64-битная целочисленная реализация Q16.16 без SSE/FPU в ядре (`-mgeneral-regs-only`), с захватом аргументов `float`/`double` из `XMM0..XMM7` через `FXSAVE` на входе в трамплин Ring 3 (`512` слотов в `R3_SHIM_BASE`).
- **Поддерживаемый OpenGL API:** `glViewport`, `glScissor`, `glEnable`/`glDisable` (`GL_BLEND`, `GL_TEXTURE_2D`, `GL_SCISSOR_TEST`), `glBlendFunc`, матрицы `GL_PROJECTION`/`GL_MODELVIEW` (`glOrtho`, `glTranslatef`, `glScalef`, `glRotatef`, `Push`/`Pop`), immediate-режим (`glBegin`/`glEnd`: `QUADS`, `TRIANGLES`, `TRIANGLE_STRIP`, `TRIANGLE_FAN`, `LINES`, `LINE_STRIP`, `LINE_LOOP`, `POINTS` с Gouraud-интерполяцией и текстурированием), текстуры RGBA/RGB/ALPHA (`glGenTextures`/`BindTexture`/`TexImage2D`/`TexSubImage2D`), Vertex Arrays (`glVertexPointer`, `glTexCoordPointer`, `glColorPointer`, `glDrawArrays`, `glDrawElements`), базовые VBO и `glGetString`/`glGetIntegerv`. Вся память живёт в `kheap` (0 утечек).
- **Расширение `libSDL2-2.0.so.0` ([sdl2_shim.h](sdl2_shim.h)):** добавлены `SDL_GL_SetAttribute`, `SDL_GL_CreateContext`, `SDL_GL_MakeCurrent`, `SDL_GL_SwapWindow`, `SDL_GL_DeleteContext`, `SDL_GL_GetProcAddress`, `SDL_GL_SetSwapInterval`, `SDL_GL_GetDrawableSize`, `SDL_GetWindowSize`, `SDL_GetCurrentDisplayMode`, `SDL_GetVersion`, `SDL_GetRelativeMouseState`, `SDL_SetRelativeMouseMode`.
- **Динамический линкер ([ring3.h](ring3.h)):** добавлена поддержка современного `DT_GNU_HASH` (`0x6ffffef5`, используемого в `DDNet-20.3` и Linux `.so`) и виртуальная регистрация `libGL.so.1` / `libEGL` / `libGLES` / `ld-linux`.
- **OpenGL 2D Демо в стиле DDNet (`/bin/gl_ddnet_demo`, [apps/gl_ddnet_demo.c](apps/gl_ddnet_demo.c), [capp.h](capp.h)):** динамически слинкованный Linux ELF64 (`libSDL2-2.0.so.0` + `libGL.so.1`) с процедурными RGBA-текстурами Tee и тайлов, Gouraud-небом, крюком (`GL_LINES`), вращающейся целью (`SDL_GL_GetProcAddress("glRotatef")`) и HUD через `glDrawArrays` (`lxrun /bin/gl_ddnet_demo`, а также в `CravgStore`).

### Снижение задержки отклика мыши (~0.1 с → <5 мс)
- **Частота PS/2 мыши `200` Гц + fast-path опроса ([kernel.c](kernel.c)):** частота опроса PS/2 поднята со 100 до 200 Гц; `key_poll()` обрабатывает байты мыши (`st & 0x21`) напрямую без вызова `fbc_sync()` и `vbox_clip_poll()` на каждом байте (опрос буфера обмена VirtualBox троттлится до 1 раза в 20 мс).
- **Полный дренаж PS/2 в SDL2 ([sdl2_shim.h](sdl2_shim.h)):** `sdl_pump_hw()` вычитывает все накопившиеся байты контроллера 8042 за один вызов `SDL_PollEvent` / `SDL_GetMouseState` / `SDL_Delay` в 32-элементную очередь событий (устраняет 4-кадровый лаг сборки 4-байтового пакета IntelliMouse), добавлены события `SDL_MOUSEBUTTONDOWN`/`UP` и `SDL_MOUSEWHEEL`.
- **Быстрый курсор в `cravgcanvas` ([wm/cravgcanvas/ccv-loop.lua](wm/cravgcanvas/ccv-loop.lua)):** добавлена аппаратно-лёгкая подмена спрайта курсора `W.cur_bg` с частичным `gfx.flip` только прямоугольников `12×19` — движение мыши больше не вызывает полную перерисовку холста `1024×768`.

---

## [0.18.0] — 2026-12-27

### Динамический загрузчик ELF64 (`.so` / `dlopen`) и SDL2 Shim
- **Динамический линкер Linux x86_64 ([ring3.h](ring3.h), [tools/mkso.py](tools/mkso.py)):** поддержка `DT_NEEDED`, `DT_SYMTAB`, `DT_STRTAB`, `DT_HASH`, `DT_RELA` и `DT_JMPREL` (`R_X86_64_GLOB_DAT`, `R_X86_64_JUMP_SLOT`, `R_X86_64_64`, `R_X86_64_RELATIVE`), загрузка реальных `.so`-библиотек с `/lib/` и `/bin/` (RAMFS и ISO9660), а также `dlopen`/`dlsym`/`dlclose` с автогенерацией 16-байтных Ring 3 трамплинов (`LX_SYS_SHIM = 500`).
- **Прослойка `libSDL2-2.0.so.0` ([sdl2_shim.h](sdl2_shim.h)):** 2D-окна поверх фреймбуфера (`SDL_CreateWindow`, `SDL_CreateRenderer`, `SDL_RenderClear`, `SDL_RenderFillRect`, `SDL_RenderDrawRect`, `SDL_RenderDrawLine`, `SDL_CreateTexture`/`UpdateTexture`/`RenderCopy`, `SDL_RenderPresent`), события клавиатуры/мыши (`SDL_PollEvent`, `SDL_GetMouseState`) и потоковый PCM-звук (`SDL_OpenAudioDevice`, `SDL_QueueAudio` → `audio_stream_push`).
- **Демо-игра `/bin/sdl2_game` + библиотека `/lib/libcravgmath.so` ([apps/sdl2_game.c](apps/sdl2_game.c), [apps/libcravgmath.c](apps/libcravgmath.c)):** настоящий динамически слинкованный Linux ELF64 Breakout (22 GOT-импорта + `DT_NEEDED` + runtime `dlopen`/`dlsym`), доступен через `lxrun /bin/sdl2_game` и в `CravgStore`.

### Второй оконный менеджер: Бесконечный Холст (`cravgcanvas`)
- **Оконный менеджер [wm/cravgcanvas/](wm/cravgcanvas/) (`cravgcanvas.lua`, `ccv-cam.lua`, `ccv-loop.lua`):** бесконечный 2D-холст с координатной сеткой, плавным зумом к курсору (`25%..200%`, колесо мыши / `Ctrl++`/`Ctrl+-`), панорамированием (ПКМ/СКМ/`Alt+ЛКМ`/`Alt+Стрелки`), интерактивной мини-картой всех окон, кнопками `Fit` / `0,0` / `100%` и полной совместимостью со всеми приложениями CravgOS на любом масштабе (`gfx.scale` + трансформация координат мыши `s2w`).
- **Выбор и переключение WM (`/etc/wm.conf`, [fbcon.h](fbcon.h), [cravgconf.lua](wm/cravgconf/cravgconf.lua), [cravginst.lua](wm/cravginst/cravginst.lua), [capp.h](capp.h)):** команды `wm [cravgwm|cravgcanvas]`, `wm set <name>`, `wm list`, переключение в Настройках (`Classic`/`Canvas`), в Инсталлере и в `CravgStore`.

### Инсталлер на самом первом запуске ОС
- **Автоматический First-Run Installer ([kernel.c](kernel.c)):** при первом запуске (пока не создан `/etc/installed`) система сразу открывает полноэкранный Arch/Void-инсталлер с выбором раскладки, логина/хоста, **оконного менеджера (`cravgwm` / `cravgcanvas`)**, диска/fstab, профиля, режима загрузки и темы, а также быстрым переходом в Live-консоль по `Esc`/`Q`.

---

## [0.17.0] — 2026-12-27

### Вытесняющая многопоточность, 4-уровневый VMM и POSIX-ядро Linux x86_64 (`lxrun`)
- **Аппаратное вытеснение потоков Ring 3 ([ring3_asm.inc](ring3_asm.inc), [ring3.h](ring3.h), [kernel.c](kernel.c)):** переназначение PIC 8259 (`0x20..0x2F`), обработчик `PIT IRQ0` (100 Гц, квант 10 мс), единый кадр `r3_trap_frame` с переключением `CR3 = 0x1000` в ядре, сохранением FPU/SSE (`FXSAVE`/`FXRSTOR`) и per-thread TLS (`IA32_FS_BASE`), плюс прерывание зависших процессов по `Ctrl+C`.
- **Динамический 4-уровневый VMM (`PML4 -> PDPT -> PD -> PT`) и большая память:** поддержка адресов `0x400000..0x7FFFFFFFFFFF` (до 256 МиБ `kheap` при >=768 МиБ ОЗУ, 0 байт утечек при освобождении), запуск как `ET_EXEC`, так и `ET_DYN` (PIE с `DT_RELA` `R_X86_64_RELATIVE`), полноценный стек ABI (`argc`/`argv[]`/`envp[]`/`auxv[]` + `AT_RANDOM`), `SYS_mmap` / `SYS_munmap` / `SYS_mprotect` / `SYS_mremap` / `SYS_brk`.
- **Потоки и синхронизация Linux ABI:** `SYS_clone` (`CLONE_VM | CLONE_THREAD | CLONE_SETTLS | CLONE_PARENT_SETTID | CLONE_CHILD_CLEARTID`), `SYS_futex` (`FUTEX_WAIT`/`FUTEX_WAKE`), `SYS_arch_prctl` (`ARCH_SET_FS`/`ARCH_GET_FS`), `SYS_set_tid_address`, `SYS_gettid`, `SYS_nanosleep`, `SYS_sched_yield`, `SYS_getrandom`, `SYS_exit` (завершение отдельного потока с `clear_child_tid`) и `SYS_exit_group`.
- **Единый POSIX VFS (64 FD: TTY, RAMFS, потоковый ISO9660, каналы, сокеты):** `open`/`openat`, `stat`/`fstat`/`newfstatat`, `lseek`, `pread64`/`pwrite64`, `readv`/`writev`, `getdents64` (для RAMFS и ISO9660), `getcwd`/`chdir`, `mkdir`/`unlink`/`rename`, `readlink("/proc/self/exe")`, `dup`/`dup2`, `fcntl`, `ioctl`, `pipe`/`pipe2`.
- **Сетевые BSD-сокеты (UDP/TCP + loopback `127.0.0.1`, [net.h](net.h), [ring3.h](ring3.h)):** перехват входящего UDP (`net_udp_rx_hook`) + локальная доставка `127.0.0.1`, сисколлы `socket`, `bind`, `connect`, `sendto`, `recvfrom`, `getsockname`, `getpeername`, `setsockopt`, `poll`/`ppoll`, `select`.
- **Многопоточный сетевой тест Linux ELF64 (`/bin/lx_ddnet_test`, [apps/lx_ddnet_test.c](apps/lx_ddnet_test.c)):** настоящий скомпилированный PIE ELF64 бинарник, проверяющий `clone` × 2 потока, per-thread TLS (`%fs:0`), SSE `fxsave`/`fxrstor`, `mmap`/`munmap` 4 МиБ, `getdents64` по ISO9660 `/bin`, `poll` + UDP `127.0.0.1:8303` (`DDNET_PING`/`DDNET_PONG`) и `futex` join.

### Расширение второстепенного формата Windows PE32+ (`winrun`)
- **Мини-Wine ([pe_loader.h](pe_loader.h)):** добавлены Win32-функции файлов (`CreateFileA`, `ReadFile`, `CloseHandle`, `GetFileSize`, `SetFilePointer`), виртуальной памяти (`VirtualAlloc`, `VirtualFree`), таймеров (`QueryPerformanceCounter`/`Frequency`), критических секций и базовый `ws2_32.dll` (UDP + loopback).

---

## [0.16.0] — 2026-12-27

### Исправление мыши
- **Исправлено колесо прокрутки PS/2 IntelliMouse ([kernel.c](kernel.c)):** убрано ошибочное обнуление отрицательных байт `0xFF` (`if (mpkt[3] & 0xF0)`) и исправлен знак прокрутки (`-z` для WM/ELF64, `z` для CLI). Прокрутка вверх и вниз снова работает корректно во всех приложениях (`CravgStore`, `liteweb`, `cravgfm`, `cravgconf`, `cravgbar`, `cravgview`, `cravgmedia`).

### Изоляция процессов, Ring 3, VMM и фундамент совместимости (Linux ELF + мини-Wine)
- **Защита от падений приложений (`CrashGuard`, [ring3_asm.inc](ring3_asm.inc), [elf.h](elf.h), [luagfx.h](luagfx.h)):** исключения процессора (`#DE`, `#UD`, `#GP`, `#PF`) внутри нативных приложений больше не роняют ОС или WM — ядро восстанавливает контекст, выгружает аварийное приложение и выводит сообщение (`appcrash` для проверки).
- **Настоящий Ring 3 + VMM + `syscall`/`sysret` ([ring3.h](ring3.h)):** 64-битная GDT с User Code/Data (`0x23`/`0x1B`), 64-битный TSS (`RSP0`), MSR `IA32_STAR`/`LSTAR`/`FMASK`/`EFER.SCE`, изолированные таблицы страниц `PML4` (ядро защищено как supervisor-only, приватные 4 КБ User-страницы `0x400000..0x7FFFFF`).
- **Запуск статических Linux x86_64 ELF64 в Ring 3 (`lxrun`):** диспетчер Linux syscalls (`read`, `write`, `open`, `close`, `brk`, `getpid`, `uname`, `clock_gettime`, `exit`, `exit_group`) + встроенный тестовый Linux-бинарник `/bin/linux_hello`.
- **Загрузчик Windows PE32+ `.exe` и мини-Wine ([pe_loader.h](pe_loader.h), `winrun`):** парсер MZ/PE32+, релокации `DIR64`, разрешение IAT к встроенным заглушкам `kernel32.dll`/`msvcrt.dll` (`GetStdHandle`, `WriteFile`, `WriteConsoleA`, `GetTickCount`, `HeapAlloc`, `HeapFree`, `ExitProcess`) + настоящий Windows `.exe` `/bin/win_hello.exe`.

### Новые игры на движке GLYPHE
- **Обновлён движок [glyphe](wm/glyphe/glyphe.lua):** добавлены целочисленные `G.isqrt`, 32-направленная тригонометрия (`cos32`/`sin32`/`atan32`/`angdiff32`) и `Map:bullet()` для top-down шутеров.
- **Nightshift ([wm/nightshift/](wm/nightshift/)):** портирован под 64-битную целочисленную Lua (3 этажа: Lobby Job, Warehouse, Penthouse; оружие ближнего/дальнего боя, бросок оружия, комбо, двери, flow-field ИИ, нативное окно `cravgwm` + `CravgStore`).
- **Blockfire ([wm/blockfire/](wm/blockfire/)):** портирован 8-направленный городской шутер (карта 148×55, здания/окна/парки/машины, 40 врагов, аптечки `+`, тройной выстрел `S`, оптимизированный ограниченный BFS без GC-спайков, нативное окно `cravgwm` + `CravgStore`).

---

## [0.15.0] — 2026-12-27

### Единая система приложений и магазин CravgStore
- **Формат бинарных пакетов `CAPP1` (`.capp`) и реестр приложений ([capp.h](capp.h)):** единое описание (`app.ini`) для нативных ELF64, Lua и WebAssembly приложений с поддержкой gzip-сжатия, SHA-256 проверки в `stas` и автоматических ассоциаций файлов (`.ch8`, `.wasm`, `.png`, `.mp3`, `.html`, `.txt` и пользовательских).
- **Графический магазин приложений `CravgStore` ([apps/cravgstore.cpp](apps/cravgstore.cpp), `/bin/cravgstore.elf`):** работает напрямую поверх `stas` (GitHub + встроенный офлайн-каталог, без отдельного сервера) — категории, поиск, бейджи типа (`ELF64` / `WASM` / `Lua`), кнопки `Open` / `Install` / `Remove`, переключатель языка `EN / RU`.
- **Кнопка `Apps` (`Прил`) на `cravgbar`**, пункты `App Store`, `CHIP-8 Emulator`, `WASM Sandbox` в `menu.xml`, команды `store`, `emu`, `wasm`, `apps`, `locale` в CLI и терминале `cravgterm`.

### Подготовка к эмуляторам, другим языкам и локализации EN/RU
- **`cravg_abi v2` ([cravg_abi.h](cravg_abi.h)):** обратно совместимое расширение ABI — микросекундный таймер `now_us()`, матрица удержания клавиш в реальном времени `key_down(scancode)`, потоковый PCM-буфер реального времени `audio_stream_push()` / `audio_stream_queued()` ([audio.h](audio.h)), уведомления `notify()`, открытие файлов по ассоциациям `open_file()`, локализация `locale_get/set()`, управление пакетами `apps_list/pkg_install/pkg_remove()`.
- **Общий C/C++ UI-тулкит ([sdk/cravg_ui.h](sdk/cravg_ui.h)) и многоязычный SDK ([sdk/README.md](sdk/README.md)):** готовые шаблоны FFI-приложений на чистом **C**, **Rust (`no_std`)** и **Zig**.
- **Безопасная песочница WebAssembly 1.0 MVP ([apps/cravgwasm.cpp](apps/cravgwasm.cpp), `/bin/cravgwasm.elf` + `/share/demo.wasm`):** изолированная 64 КБ линейная память с проверкой границ и лимитом инструкций на кадр (невозможно уронить или повесить ядро), запуск из CLI (`wasm /share/demo.wasm`) и в окне WM (60 FPS).
- **Эмулятор CHIP-8 ([apps/cravgemu.cpp](apps/cravgemu.cpp), `/bin/cravgemu.elf`):** полноценный 35-опкодовый эмулятор на ABI v2 с 60 Гц таймером, удержанием клавиш, PCM-бипером 440 Гц, 3 встроенными играми (*Pong*, *Breakout*, *Demo*) и загрузкой `.ch8` файлов.
- **Локализация интерфейса `EN / RU`:** встроенный UTF-8→CP866 рендеринг кириллицы в `gx_text()` / `gx_textw()` ([gfx.h](gfx.h)) и UTF-8-корректный `U.fit()` в WM, настройка `/etc/locale.conf` и мгновенное переключение `EN / RU` в `cravgconf` и `CravgStore`.

---

## [0.14.0] — 2026-12-27

### Поддержка реального железа
- **Мульти-драйвер Ethernet-карт ([nic.h](nic.h)):** единый автоопределяемый стек сетевых адаптеров с общим пулом буферов (0 лишних КБ в `.bigbss`):
  - **Intel e1000 / e1000e** (расширенный список 23 PCI ID + 64-битные BAR);
  - **Realtek RTL8139** (`0x10EC:0x8139`);
  - **Realtek RTL8168 / RTL8169 / RTL8111 / RTL8125** (`0x10EC:0x8168/8169/8136/8167/8125` — большинство современных материнских плат и ноутбуков);
  - **VirtIO-Net** (`0x1AF4:0x1000` для KVM/QEMU/Proxmox).
- **Драйвер Intel HD Audio ([audio.h](audio.h)):** поддержка современного PCI HDA (`class 04:03`) с MMIO, Immediate Command Interface (`ICW`/`IRR`), автообнаружением Audio Output DAC и Pin Complex (Line Out / Speaker / HP Out), `EAPD` и BDL DMA 48 кГц стерео. Порядок автоопределения: **Intel HDA → Intel AC'97 → Sound Blaster 16 → PC Speaker**.
- **ACPI питание и перезагрузка ([acpi.h](acpi.h)):** парсер `RSDP` / `RSDT` / `XSDT` / `FADT` / `DSDT` (`_S5_` AML) для аппаратного выключения **`poweroff` / `shutdown`** (с fallback-портами VirtualBox/QEMU/Bochs) и надёжной перезагрузки (`ACPI Reset Register` → `PCI 0xCF9` → `PS/2 0x64` → Triple Fault).
- **Диагностика железа (`hwinfo` и расширенный `lspci`):** отображение CPU-флагов (`SSE`/`SSE2`/`SSE3`/`SSE4`/`AVX`/`TSC`), ACPI, активного сетевого и звукового драйвера, SATA/AHCI/NVMe/FAT32 и контроллеров USB (`xHCI`/`EHCI`/`OHCI`/`UHCI`). Усилена защита PS/2 мыши от рассинхронизации на реальных тачпадах.

### QoL и исправления
- **Исправлено воспроизведение `intro.cva` в `CravgMedia` ([apps/cravgmedia.cpp](apps/cravgmedia.cpp)):** реализован точный декодер формата `CVA1` (16-байтный заголовок, таблица кадров, 16-цветный RLE и 8→16-бит PCM аудиопоток) — вместо тёмного экрана теперь отображается цветная анимация со звуком.
- **Тайлинг окон (Aero Snap) в `cravgwm`:** `Super+Left` / `Super+Right` (левая/правая половина экрана), `Super+Up` (развернуть), `Super+Down` (свернуть).
- **Скриншоты рабочего стола в один клик:** `Super+S`, пункт в меню рабочего стола или команда `shot` в `cravgterm` сохраняют экран в `/home/shot_HHMMSS.bmp` (`gfx.save_shot`).
- **Улучшения `cravgbar` и меню питания:** часы перемещены в правый угол рядом с кнопкой **`Pwr`**, добавлены пункты `Screenshot`/`Reboot`/`Poweroff` в меню рабочего стола, прокрутка громкости колесом мыши на значке `V80` в трее.

---

## [0.13.0] — 2026-12-26

### Оптимизация ОЗУ до ~3.5 МиБ в фоне
- **Ленивые динамические буферы ядра:** перенесены из статической секции `.bigbss` в `kheap` (выделяются только при обращении и освобождаются сразу после использования):
  - статический массив `fsdata` (`1 МиБ`) удалён — RAMFS полностью динамическая;
  - буферы декодеров `image.h` (`im_r/g/b/a/n` `1.07 МиБ` и прогрессивный `ij_dcs` `768 КиБ`) выделяются ровно под размер картинки и освобождаются после декодирования (разрешение GUI-декода при этом выросло до `640x480`);
  - резервные статические буферы `lua_heap_def` (`2 МиБ` -> `384 КиБ`) и `kheap_fallback` (`512 КиБ` -> `256 КиБ`) уменьшены.
- Итоговый статический след ОС в памяти снижен с **~8.2 МиБ до ~3.5 МиБ** (`ram_used_kib()`).

### Безлимитная ФС, CravgFS v3, SATA AHCI и FAT32
- **Снято ограничение 8192 байт на размер файла ([fs.h](fs.h)):** файлы в RAMFS динамически растут в `kheap` до любых доступных в ОЗУ размеров (фото, MP3, OGG, MPEG-1 видео, пакеты); число слотов увеличено до `256`, максимальная длина имени — до `47` символов.
- **CravgFS v3 ([storage.h](storage.h)):** потоковое сохранение и загрузка файлов произвольного размера на жёсткий диск с автоматической миграцией существующих дисков `CravgFS v2`.
- **Драйвер SATA AHCI DMA ([storage.h](storage.h)) и FAT32 чтение/запись ([fat32.h](fat32.h)):** поддержка PCI AHCI (`class 0x01/0x06/0x01`), второго IDE-диска (`ata1`), разделов MBR (`0x0B`/`0x0C`) и superfloppy, 8.3 и длинных имён LFN; консольные команды `fatls`, `fatget`, `fatput` и отображение `sda`/`ata1` в `lsblk`.

### HTTP `gzip`, загрузки до 16 МиБ и раскладка RU/EN
- **RFC 1952 `gzip` в HTTP/HTTPS ([http.h](http.h), [image.h](image.h)):** браузер отправляет `Accept-Encoding: gzip, identity` и прозрачно распаковывает `Content-Encoding: gzip` через встроенный DEFLATE-движок (ускорение загрузки крупных сайтов вроде Википедии в 4–5× раз).
- **Динамический сетевой буфер до 16 МиБ ([kernel.c](kernel.c)):** адаптивно подбирается под объём свободной `kheap` (до 128 МиБ кучи при 512+ МиБ ОЗУ).
- **Общесистемная раскладка RU/EN (`Alt+Shift` / `Ctrl+Shift` / `F12`):** работает в консоли, `cravgwm`, Lua-приложениях и нативном `liteweb.elf` (автоконвертация CP866 → UTF-8 для адресной строки, HTML-форм `<input>` и поиска `Ctrl+F`).

### Новые медиаформаты и нативные ELF64-приложения
- **Просмотрщик фото `/bin/cravgview.elf` ([apps/cravgview.cpp](apps/cravgview.cpp), [apps/webp_dec.h](apps/webp_dec.h)):** поддержка **WebP** (полный VP8L lossless по RFC 9649), **PNG**, **JPEG**, **GIF**, **BMP**; масштабирование (`+`/`-`/`Fit`/`100%`/колесо), панорамирование, галерея `/downloads/` и кнопка **Wallpaper** (установка любого фото на обои рабочего стола).
- **Аудио/видео плеер `/bin/cravgmedia.elf` ([apps/cravgmedia.cpp](apps/cravgmedia.cpp), [apps/media_codecs.c](apps/media_codecs.c)):** нативное воспроизведение **MP3** (`minimp3`), **OGG Vorbis** (`stb_vorbis`), **MPEG-1 Video + MP2 Audio** (`pl_mpeg`), **WAV** и **CVA1** с плейлистом, осциллографом, полосой прогресса и регулировкой громкости. В `/share/` добавлены компактные демо-файлы (`demo.webp`, `demo.mp3`, `demo.ogg`, `demo.mpg`).

### Обновлённый браузер `liteweb.elf` и трей `cravgbar`
- **Безлимитные загрузки в `liteweb.elf` ([apps/liteweb.cpp](apps/liteweb.cpp)):** скачивание любых фото (`PNG`/`JPEG`/`GIF`/`WebP`/`BMP`), аудио (`MP3`/`OGG`/`WAV`), видео (`MPG`/`MPEG`/`CVA`) и пакетов в `/downloads/<полное_имя>` с превью и кнопками мгновенного открытия в `CravgView` / `CravgMedia` (`api->wm_launch`); сохранение картинок правым кликом; менеджер загрузок `about:downloads`; закладки (`*` / `Ctrl+D` / `about:bookmarks`); поиск по странице (`Ctrl+F`); поддержка WebP на веб-страницах.
- **Системный трей в `cravgbar` ([wm/cravgbar/cravgbar.lua](wm/cravgbar/cravgbar.lua)):** индикаторы **RAM** (клик открывает Task Manager), **NET**, **Громкость** (клик регулирует звук) и **RU/EN** (клик переключает раскладку), кнопки быстрого запуска `Web`, `View`, `Media`; автоассоциации всех фото/медиаформатов в `cravgfm`.

---

## [0.12.0] — 2026-12-24

### Нативный браузер на движке `litehtml 0.10` (`liteweb.elf`)
- **Порт `litehtml 0.10` + `gumbo` (C99/C++17):** полноценный HTML5-парсер и CSS3-движок вёрстки (блочная модель, `display: flex`, таблицы, границы, градиенты, каскад стилей, внешние `<link rel="stylesheet">`) скомпилированы в автономный релоцируемый ELF64-модуль `/bin/liteweb.elf` (`~1.13 МиБ`, нулевые внешние зависимости).
- **Поддержка C++17 STL ([sdk/cravg_stl_rt.cpp](sdk/cravg_stl_rt.cpp)):** реализованы узлы `std::map`/`std::set` (RB-tree), `std::list`, инстанциация `std::string`, математика SSE2 (`sqrt`, `pow`, `sin`/`cos`/`tan`/`atan2`, `floor`/`ceil`/`round`/`fmod`) и C stdlib (`strtol`, `strcasecmp`, `memchr`).
- **Сглаженные пропорциональные UTF-8 шрифты ([tools/gen_fontpack.py](tools/gen_fontpack.py), [apps/fontpack.h](apps/fontpack.h)):** пакет `/share/fonts.cfp` (13 начертаний Segoe UI Regular/Bold и Consolas, 12–32 px, полная Латиница + Кириллица + веб-типографика) с альфа-смешиванием прямо в ARGB-поверхность.
- **Функции браузера ([apps/liteweb.cpp](apps/liteweb.cpp)):**
  - панель инструментов (`<`, `>`, `R`, `Home`, `Demo`, адресная строка с `Ctrl+L`/`Ctrl+C`/`Ctrl+V`, `Go`), полоса прокрутки, колесо мыши, подсветка ссылок в строке состояния;
  - интерактивные HTML-формы (`<input type="text">`, `<input type="submit">`, `<button>`, `<form action=... method="get">`) — работает поиск в Википедии и встроенная форма `about:demo`;
  - кэш картинок (`PNG`/`JPEG`/`GIF`/`BMP`) и внешних `.css`, динамический буфер HTTP/TLS до **1 МиБ** в `kheap` с автоматическим переходом по редиректам (`http_get_follow` в `abi_http_get`), загрузка бинарных файлов в `/downloads/`, локальные страницы `about:start`, `about:demo`, `iso://...` и `file://...`;
  - интеграция в `cravgwm`: кнопка `LiteWeb` на панели `cravgbar`, пункт `LiteWeb Browser` в `cravgrun`, горячая клавиша `Super+B`, команды `liteweb` / `browser` / `lw` в `cravgterm`.
- **Производительность и стабильность ядра/runtime под C++ SSE:**
  - исправлено 16-байтовое выравнивание стека `RSP` перед `call kmain` / `exception_handler` / `shell_main` ([boot_iso.s](boot_iso.s), [boot.s](boot.s), [kernel.c](kernel.c)) для корректной работы SSE-инструкций `movaps` на реальном железе и VirtualBox;
  - аллокатор [kheap.h](kheap.h) переведён на O(1) сегрегированный free-list (10 корзин размеров + coalescing), ускорив парсинг крупных веб-страниц (включая статьи Википедии > 600 КиБ) на порядки;
  - добавлено форматирование `%f`/`%g` в `vsnprintf` ([sdk/cravg_rt.cpp](sdk/cravg_rt.cpp)) для точного кэширования шрифтов `litehtml` по размеру.

---

## [0.11.0] — 2026-12-24

### Платформа нативных C/C++ ELF64-приложений (подготовка к браузеру `litehtml` 0.12.0)
- **Включение SSE/SSE2 в ядре (`cpu_enable_sse`):** разрешены вычисления с плавающей точкой (`float`/`double`) и инструкции SSE2 для нативных C++ приложений и будущих движков (`litehtml`, `stb_truetype`).
- **Динамическая куча в верхней памяти ([kheap.h](kheap.h)):** аллокатор `kmalloc`/`kcalloc`/`krealloc`/`kfree`/`kmalloc_aligned` с выравниванием по 16 байт и слиянием свободных блоков (8–48 МиБ в зависимости от объёма ОЗУ + резервная куча 512 КиБ), команда `heap` и Lua-вызов `os.heap()`.
- **Драйвер ATAPI CD-ROM и парсер ISO9660 ([iso9660.h](iso9660.h)):** чтение файлов произвольного размера (> 8192 Б) напрямую с загрузочного ISO-образа; скрипт [mkiso.py](mkiso.py) расширен опцией `--tree iso_root` для упаковки `/bin/*.elf` и `/share/*` в ISO9660; добавлены консольные команды `isols`, `isocat` и отображение `cd0` в `lsblk`.
- **Загрузчик релоцируемых ELF64 ([elf.h](elf.h)) и упаковщик [tools/mkelf.py](tools/mkelf.py):** загрузка стандартных `ET_DYN` (`R_X86_64_RELATIVE`) и `ET_EXEC` образов в `kheap` по произвольному адресу (поддержка одновременного запуска до 16 нативных приложений), кроссплатформенная конвертация PE32+ (MinGW) → ELF64 `ET_DYN`.
- **Системный ABI v1 ([cravg_abi.h](cravg_abi.h)) и C++ SDK ([sdk/cravg_sdk.h](sdk/cravg_sdk.h), [sdk/cravg_rt.cpp](sdk/cravg_rt.cpp)):** единая таблица функций ядра (`malloc`/`free`, `fs`, `iso`, `gfx` с прямым доступом к буферу ARGB `u32*`, `http_get`, декодер PNG/JPEG/GIF, `audio`, буфер обмена), минимальный C/C++ runtime (`new`/`delete`, глобальные конструкторы, `cravg::Vector`, `cravg::String`), линкер-скрипты `sdk/app_pe.ld` и `sdk/app_elf.ld`.
- **Нативные C++ приложения и мост в `cravgwm`:**
  - [apps/cravgdemo.cpp](apps/cravgdemo.cpp) (`/bin/demo.elf`): нативное C++ окно с прямым пиксельным растеризатором ARGB, интерактивными кнопками, проверкой `kheap`, аудио и чтением `/share/v011.txt` с ISO9660;
  - [apps/hello.cpp](apps/hello.cpp) (`/bin/hello.elf`): минимальный шаблон нативного C++ CLI/WM приложения;
  - мост `native.*` в [luagfx.h](luagfx.h) и WM-обёртка [wm/cravgnative/cravgnative.lua](wm/cravgnative/cravgnative.lua) (`demo`, `hello`, `native /bin/...` в `cravgterm`, `exec /bin/...` в консоли).

---

## [0.10.0] — 2026-12-05

### Архитектура и версионирование
- Введён единый источник версии [version.h](version.h) + [VERSION](VERSION) (`0.10.0`): синхронизированы ядро, UEFI-загрузчик (`boot_efi.c`), `http.h` User-Agent, `fbcon.h`, `fastfetch`, центр настроек, документация и среда Lua (`_G.CRAVGOS_VERSION`, `os.version()`).
- Вынесены модульные заголовки: [audio.h](audio.h) (звуковая подсистема и декодер WAV/CVA) и [storage.h](storage.h) (ATA PIO, `/etc/fstab`, `/mnt`, `mount`/`umount`/`lsblk`/`mkfs`, TUI-инсталлятор).
- История релизов вынесена в отдельный [CHANGELOG.md](CHANGELOG.md), архитектура и карта модулей/памяти описаны в [ARCHITECTURE.md](ARCHITECTURE.md).

### Звук и медиаплеер (`audio.h`, `cravgplay`)
- **Аппаратный звук:** добавлен PCI-драйвер **Intel ICH AC'97** (`0x8086:0x2415` и совместимые, 32-записный BDL DMA-буфер 48 кГц стерео), драйвер **Sound Blaster 16** (ISA DSP `0x220`) и fallback на PC Speaker (`0x42/0x61`).
- **Синтезатор и декодер WAV:** программный PCM-микшер для тонов (`beep`, `audio.tone`), встроенное полифоническое демо и декодер RIFF/WAVE PCM (8/16 бит, моно/стерео с ресемплингом).
- **Видеоформат `.cva` и плеер `cravgplay`:** контейнер Cravg Video Animation (индексированные кадры RLE + PCM-аудио), встроенные демо-файлы `/home/chime.wav` и `/home/intro.cva`, консольная команда `play` / `audioinfo` и нативное графическое окно `cravgplay` в `cravgwm` с визуализацией спектра, скраббером, громкостью и ассоциациями `.wav`/`.cva` в `cravgfm`.

### Загрузка файлов, фото и установка пакетов из браузера (`cravgweb`)
- `cravgweb` больше не отклоняет бинарные URL: поддерживается предпросмотр картинок (`PNG`/`JPEG`/`GIF`/`BMP`), `.stp`-пакетов `stas`, медиа `.wav`/`.cva` и произвольных файлов.
- Реализованы действия прямо из браузера: сохранение файлов и фото в `/home/` или `/downloads/` (`Save` / экспорт `.bmp`), открытие изображений в `cravgpaint`, установка обоев (`cravgbg`), воспроизведение медиа в `cravgplay` и **установка бинарных/связочных `.stp`-пакетов в один клик** через `stas` (`web.dl_install()`), в том числе пакетов крупнее лимита одного файла RAMFS (8192 Б).

### Инсталлятор ОС (`cravginst`, `installer`) и монтирование (`fstab`, `/mnt`)
- Реализована модель монтирования в [storage.h](storage.h): каталог `/mnt`, конфиг `/etc/fstab`, команды `lsblk`, `mount` (`mount -a`), `umount`, `mkfs` (разметка/форматирование `/dev/ata0` под `CravgFS v2`).
- Новый пошаговый инсталлятор в стиле **Arch Linux (`archinstall`) / Void Linux (`void-installer`)**:
  - графическое окно **`cravginst`** в `cravgwm` и текстовый TUI **`installer` / `install`** в консоли;
  - настройка раскладки (`US`/`RU`), имени пользователя и хоста, форматирование `/dev/ata0` и предпросмотр `/etc/fstab`, выбор профиля пакетов `stas` (`cravgwm`, `cravgplay`, `luaide`, `kvak`), режима загрузки (`wmboot`/`textboot`), темы и логотипа `fastfetch`, запись на диск и перезагрузка.

---

## [0.9.3] — 2026-12-01

### Память, производительность и исправления
- **Динамическая Lua-куча в верхней ОЗУ (`lua_set_arena`, `ram_arenas_calc`):** расширение с 2,5 МиБ до **8–24 МиБ** (на машинах от 56 до 512+ МиБ) с пропорциональными слотами вложенной VM для `os.run_tty`.
- Устранён троттлинг сборщика мусора в `C_PCALL` (с `110 000+` до единиц сборок), увеличен стек меток GC до `16384`.
- Добавлен движок **GLYPHE 0.1** и игра **KVAK** (`stas install kvak`) с нативным окном в `cravgwm` и разреженным строковым тайлмапом.
- Исправлена ошибка `attempt to call a nil value` при нажатии кнопок логотипа `fastfetch` в `cravgconf` (замена неподдерживаемого `string.gsub` на plain `find`/`sub`).
- Добавлен диспетчер задач и трассировщик фризов **`cravgtask`** и новый логотип `279` для `fastfetch`.

---

## [0.9.2] — 2026-11-28
- Стабилизация `http.h`, `tls.h`, `net.h`, `stas.h` и `fs.h` (очистка TLS-состояния, защита от циклов редиректа и переполнения чанков, откат при переполнении RAMFS).
- Центр настроек `cravgconf`, конфиги XML (`cravgweb.xml`, `fetch.xml`, `cravgedit.xml`, `cravgpaint.xml`), запуск консольных команд внутри `cravgterm`, GUI-браузер `cravgweb` и редактор `cravgpaint`.

---

## [0.9.0] — 2026-11-20
- Пиксельный режим VBE (`1024x768x32`), команды `wmboot` / `textboot` / `gfxinfo`, консоль поверх пикселей (`fbcon.h`).
- Оконный менеджер `cravgwm` в стиле Openbox с композитором (`cravgcomp`), панелью (`cravgbar`), обоями (`cravgbg`), лаунчером (`cravgrun`), терминалом (`cravgterm`), файловым менеджером (`cravgfm`) и связками `--stas-bundle` / `--needs`.
- Файловая система RAMFS `128 x 8192 Б` и формат диска ATA v2 с автомиграцией.
