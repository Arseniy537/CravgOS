# Changelog Cravgos

Все заметные изменения проекта документируются в этом файле.
Единая версия системы задаётся в [version.h](version.h) и [VERSION](VERSION) (глобально доступна в C как `CRAVGOS_VERSION` / `cravgos_version` и в Lua как `CRAVGOS_VERSION` / `os.version()`).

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
