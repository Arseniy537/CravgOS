# CravgOS 0.15.0 Multi-Language Application SDK (ABI v2)

CravgOS запускает приложения 4 способами — все объединены в единую систему приложений (`.capp` + `app.ini` + `CravgStore`):

1. **Нативные C / C++17 (ELF64)** — прямой доступ к `cravg_abi.h` и `sdk/cravg_ui.h` (браузер, плеер, эмуляторы, игры).
2. **Rust (`no_std`, `x86_64` ELF64)** — см. `examples/rust_app/src/lib.rs`.
3. **Zig (`x86_64` ELF64)** — см. `examples/zig_app/main.zig`.
4. **WebAssembly (`.wasm`, WASM 1.0 MVP)** — безопасная песочница `/bin/cravgwasm.elf` (можно собирать из Rust, Zig, C, AssemblyScript, Go).
5. **Lua-скрипты (`stas`)** — быстрые утилиты и плагины для `cravgwm`.

---

## Быстрая сборка нативного C-приложения
```bash
gcc -I../.. -I.. -m64 -fPIC -fno-builtin -fno-stack-protector -mno-red-zone -Os \
    -c examples/c_app/main.c -o c_app.o
ld -m elf_x86_64 -pie -T app_elf.ld -o c_app.elf c_app.o
```
(На Windows с MinGW см. `Makefile` — `ld --image-base 0x10000000 --dynamicbase -T sdk/app_pe.ld` + `python tools/mkelf.py`.)

## Сборка Rust (`no_std`) -> ELF64
```bash
rustc --target x86_64-unknown-none --crate-type staticlib -C relocation-model=pic -C opt-level=s \
      examples/rust_app/src/lib.rs -o rust_app.a
ld -m elf_x86_64 -pie -T app_elf.ld -o rust_app.elf --whole-archive rust_app.a
```

## Сборка Zig -> ELF64
```bash
zig build-obj -target x86_64-freestanding -fPIC -OReleaseSmall examples/zig_app/main.zig
ld -m elf_x86_64 -pie -T app_elf.ld -o zig_app.elf main.o
```

## Сборка WebAssembly (`.wasm`) для безопасной песочницы CravgWASM
Импорты хоста (модуль `"env"`):
- `fill_rect(x: i32, y: i32, w: i32, h: i32, rgb: i32)`
- `draw_text(x: i32, y: i32, ptr: i32, len: i32, rgb: i32)`
- `time_ms() -> i32`
- `key_down(scancode: i32) -> i32`
- `print(ptr: i32, len: i32)`

Экспорты модуля:
- `on_frame(w: i32, h: i32)` — вызывается каждый кадр в окне WM (60 FPS);
- `main() -> i32` — точка входа при запуске из консоли (`wasm /path/app.wasm`).

## Упаковка в бинарный пакет `.capp` для `stas` / `CravgStore`
Положите `app.ini` и бинарник (`.elf` / `.wasm` / `.lua`) в одну папку и упакуйте форматом `CAPP1`:
```ini
name=My App
name_ru=Моё приложение
category=Games
type=native
exec=cravgnative /apps/myapp/myapp.elf
ext=myf
desc=Short English description
desc_ru=Короткое описание на русском
```
