/* capp.h - единая система приложений CravgOS 0.15.0:
 *  - формат бинарных пакетов CAPP1 (.capp: манифест + ресурсы + ELF64/WASM/Lua, опционально gzip)
 *  - реестр приложений (встроенные нативные ELF64 + установленные /apps/<id>/app.ini + stas Lua)
 *  - ассоциации расширений файлов (.ch8, .wasm, .png, .mp3, .html, .txt и пользовательские)
 *  - локализация интерфейса ОС (EN / RU, /etc/locale.conf)
 */
#ifndef CAPP_H
#define CAPP_H

#ifndef CAPP_SYNC_FS
#define CAPP_SYNC_FS() do {} while (0)
#endif

static char capp_lang[4] = "en";

static int capp_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}
static int capp_ieq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return *a == 0 && *b == 0;
}
static int capp_slen(const char *s) {
    int n = 0; if (!s) return 0;
    while (s[n]) n++;
    return n;
}
static void capp_apnd(char *dst, int *pos, int cap, const char *s) {
    if (!dst || !pos || !s) return;
    while (*s && *pos < cap - 1) dst[(*pos)++] = *s++;
    dst[*pos] = 0;
}
static u16 capp_u16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static u32 capp_u32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

/* ===================== Локализация EN / RU ===================== */
static const char *capp_locale_get(void) { return capp_lang; }

static void capp_locale_load(void) {
    capp_lang[0] = 'e'; capp_lang[1] = 'n'; capp_lang[2] = 0;
    int fi = fs_resolve("/etc/locale.conf");
    if (fi < 0 || fsn[fi].dir || fsn[fi].size < 2 || !fsdata[fi]) return;
    const char *s = (const char *)fsdata[fi];
    int n = fsn[fi].size;
    for (int i = 0; i + 1 < n; i++) {
        if ((s[i] == 'r' || s[i] == 'R') && (s[i + 1] == 'u' || s[i + 1] == 'U')) {
            if (i == 0 || s[i - 1] == '=' || s[i - 1] == ' ' || s[i - 1] == '\n') {
                capp_lang[0] = 'r'; capp_lang[1] = 'u'; capp_lang[2] = 0;
                return;
            }
        }
    }
}

static int capp_locale_set(const char *lang) {
    if (!lang || !lang[0]) return -1;
    if ((lang[0] == 'r' || lang[0] == 'R') && (lang[1] == 'u' || lang[1] == 'U')) {
        capp_lang[0] = 'r'; capp_lang[1] = 'u'; capp_lang[2] = 0;
    } else if ((lang[0] == 'e' || lang[0] == 'E') && (lang[1] == 'n' || lang[1] == 'N')) {
        capp_lang[0] = 'e'; capp_lang[1] = 'n'; capp_lang[2] = 0;
    } else {
        return -1;
    }
    if (fs_resolve("/etc") < 0) fs_create("/etc", 1);
    int fi = fs_resolve("/etc/locale.conf");
    if (fi < 0) fi = fs_create("/etc/locale.conf", 0);
    if (fi >= 0 && !fsn[fi].dir) {
        char buf[24]; int p = 0; buf[0] = 0;
        capp_apnd(buf, &p, (int)sizeof buf, "lang=");
        capp_apnd(buf, &p, (int)sizeof buf, capp_lang);
        capp_apnd(buf, &p, (int)sizeof buf, "\n");
        fs_write(fi, buf, p, 0);
        CAPP_SYNC_FS();
    }
    return 0;
}

/* ===================== Бинарные пакеты CAPP1 (.capp) ===================== */
/* Формат:
 *   [0..5]   "CAPP1\n"
 *   [6..7]   u16 flags (bit 0 = gzip-сжатый payload)
 *   [8..9]   u16 nfiles (1..64)
 *   [10..13] u32 payload_len
 *   [14..]   payload: nfiles записей [u16 path_len][u32 data_len][path][data]
 */
static int capp_is_pkg(const u8 *data, u32 len) {
    return data && len >= 14u &&
           data[0] == 'C' && data[1] == 'A' && data[2] == 'P' &&
           data[3] == 'P' && data[4] == '1' && data[5] == '\n';
}

static void capp_mkdir_p(const char *path) {
    char tmp[128]; int n = 0;
    if (!path || path[0] != '/') return;
    for (int i = 0; path[i] && n < (int)sizeof tmp - 1; i++) {
        if (i > 0 && path[i] == '/') {
            tmp[n] = 0;
            if (fs_resolve(tmp) < 0) fs_create(tmp, 1);
        }
        tmp[n++] = path[i];
    }
}

static int capp_path_safe(const char *p) {
    if (!p || !p[0]) return 0;
    for (int i = 0; p[i]; i++) {
        if (p[i] == '.' && p[i + 1] == '.') return 0;
    }
    if (p[0] == '/') {
        /* Разрешаем установку только в /apps/, /home/, /etc/ */
        int ok = 0;
        if (p[1]=='a' && p[2]=='p' && p[3]=='p' && p[4]=='s' && p[5]=='/') ok = 1;
        if (p[1]=='h' && p[2]=='o' && p[3]=='m' && p[4]=='e' && p[5]=='/') ok = 1;
        if (p[1]=='e' && p[2]=='t' && p[3]=='c' && p[4]=='/') ok = 1;
        return ok;
    }
    return 1;
}

static int capp_install_buf(const char *pkg_name, const u8 *data, u32 len, char *err, int err_cap) {
    if (err && err_cap > 0) err[0] = 0;
    if (!capp_is_pkg(data, len)) {
        int p = 0; capp_apnd(err, &p, err_cap, "not a CAPP1 package");
        return -1;
    }
    u16 flags = capp_u16(data + 6);
    u16 nfiles = capp_u16(data + 8);
    u32 raw_len = capp_u32(data + 10);
    if (nfiles == 0 || nfiles > 64u) {
        int p = 0; capp_apnd(err, &p, err_cap, "invalid CAPP1 file count");
        return -2;
    }
    const u8 *pay = data + 14;
    u32 pay_len = len - 14u;
    u8 *dec = 0;
    if (flags & 1u) {
#ifdef CAPP_GUNZIP_ALLOC
        u32 dsz = 0;
        dec = CAPP_GUNZIP_ALLOC(pay, pay_len, &dsz);
        if (!dec || dsz < 6u) {
            if (dec) kfree(dec);
            int p = 0; capp_apnd(err, &p, err_cap, "CAPP1 gzip inflate failed");
            return -3;
        }
        pay = dec; pay_len = dsz;
#else
        int p = 0; capp_apnd(err, &p, err_cap, "gzip unsupported in this build");
        return -3;
#endif
    } else if (raw_len > pay_len) {
        int p = 0; capp_apnd(err, &p, err_cap, "truncated CAPP1 payload");
        return -4;
    }

    if (fs_resolve("/apps") < 0) fs_create("/apps", 1);
    u32 off = 0;
    int installed = 0;
    for (u16 i = 0; i < nfiles; i++) {
        if (off + 6u > pay_len) { installed = -5; break; }
        u16 plen = capp_u16(pay + off);
        u32 dlen = capp_u32(pay + off + 2);
        off += 6u;
        if (plen == 0 || plen >= 96u || off + (u32)plen + dlen > pay_len) { installed = -6; break; }
        char rpath[96];
        for (u16 k = 0; k < plen; k++) rpath[k] = (char)pay[off + k];
        rpath[plen] = 0;
        off += plen;
        const u8 *fdata = pay + off;
        off += dlen;
        if (!capp_path_safe(rpath)) { installed = -7; break; }
        char full[128]; int fp = 0; full[0] = 0;
        if (rpath[0] == '/') {
            capp_apnd(full, &fp, (int)sizeof full, rpath);
        } else {
            capp_apnd(full, &fp, (int)sizeof full, "/apps/");
            capp_apnd(full, &fp, (int)sizeof full, (pkg_name && pkg_name[0]) ? pkg_name : "pkg");
            capp_apnd(full, &fp, (int)sizeof full, "/");
            capp_apnd(full, &fp, (int)sizeof full, rpath);
        }
        capp_mkdir_p(full);
        int fi = fs_resolve(full);
        if (fi < 0) fi = fs_create(full, 0);
        if (fi < 0 || fsn[fi].dir || fs_write(fi, (const char *)fdata, (int)dlen, 0) != (int)dlen) {
            installed = -8; break;
        }
        installed++;
    }
    if (dec) kfree(dec);
    if (installed < 0) {
        int p = 0; capp_apnd(err, &p, err_cap, "CAPP1 unpack write error");
        return installed;
    }
    CAPP_SYNC_FS();
    return installed;
}

/* ===================== Парсер app.ini ===================== */
struct capp_manifest {
    char id[24];
    char name[32];
    char name_ru[48];
    char cat[16];
    char type[12];  /* native | lua | wasm */
    char exec[128];
    char ext[48];   /* расширения через запятую без точки: ch8,c8 */
    char desc[64];
    char desc_ru[96];
};

static void capp_parse_ini(const char *id, const char *txt, int len, struct capp_manifest *m) {
    for (unsigned i = 0; i < sizeof(*m); i++) ((u8 *)m)[i] = 0;
    int p = 0; capp_apnd(m->id, &p, (int)sizeof m->id, id);
    p = 0; capp_apnd(m->name, &p, (int)sizeof m->name, id);
    p = 0; capp_apnd(m->cat, &p, (int)sizeof m->cat, "Tools");
    p = 0; capp_apnd(m->type, &p, (int)sizeof m->type, "native");
    if (!txt || len <= 0) return;
    int i = 0;
    while (i < len) {
        int ls = i;
        while (i < len && txt[i] != '\n' && txt[i] != '\r') i++;
        int le = i;
        while (i < len && (txt[i] == '\n' || txt[i] == '\r')) i++;
        while (ls < le && (txt[ls] == ' ' || txt[ls] == '\t')) ls++;
        if (ls >= le || txt[ls] == '#' || txt[ls] == ';' || txt[ls] == '[') continue;
        int eq = -1;
        for (int k = ls; k < le; k++) if (txt[k] == '=') { eq = k; break; }
        if (eq < 0) continue;
        char key[20], val[96];
        int kl = 0, vl = 0;
        for (int k = ls; k < eq && kl < (int)sizeof key - 1; k++) {
            char ch = txt[k]; if (ch == ' ' || ch == '\t') continue;
            if (ch >= 'A' && ch <= 'Z') ch += 32;
            key[kl++] = ch;
        }
        key[kl] = 0;
        int vs = eq + 1;
        while (vs < le && (txt[vs] == ' ' || txt[vs] == '\t')) vs++;
        while (le > vs && (txt[le - 1] == ' ' || txt[le - 1] == '\t')) le--;
        for (int k = vs; k < le && vl < (int)sizeof val - 1; k++) val[vl++] = txt[k];
        val[vl] = 0;
        char *dst = 0; int dcap = 0;
        if (capp_eq(key, "name")) { dst = m->name; dcap = (int)sizeof m->name; }
        else if (capp_eq(key, "name_ru")) { dst = m->name_ru; dcap = (int)sizeof m->name_ru; }
        else if (capp_eq(key, "category") || capp_eq(key, "cat")) { dst = m->cat; dcap = (int)sizeof m->cat; }
        else if (capp_eq(key, "type")) { dst = m->type; dcap = (int)sizeof m->type; }
        else if (capp_eq(key, "exec")) { dst = m->exec; dcap = (int)sizeof m->exec; }
        else if (capp_eq(key, "ext") || capp_eq(key, "mime")) { dst = m->ext; dcap = (int)sizeof m->ext; }
        else if (capp_eq(key, "desc")) { dst = m->desc; dcap = (int)sizeof m->desc; }
        else if (capp_eq(key, "desc_ru")) { dst = m->desc_ru; dcap = (int)sizeof m->desc_ru; }
        if (dst) { int dp = 0; dst[0] = 0; capp_apnd(dst, &dp, dcap, val); }
    }
    if (!m->name_ru[0]) { int dp = 0; capp_apnd(m->name_ru, &dp, (int)sizeof m->name_ru, m->name); }
    if (!m->desc_ru[0]) { int dp = 0; capp_apnd(m->desc_ru, &dp, (int)sizeof m->desc_ru, m->desc); }
}

/* ===================== Единый каталог и ассоциации файлов ===================== */
struct capp_builtin {
    const char *id, *name, *name_ru, *cat, *type, *exec, *ext, *desc, *desc_ru;
};

static const struct capp_builtin CAPP_BUILTINS[] = {
    {"liteweb",    "CravgOS Web",    "Браузер Web",    "Internet", "native", "cravgnative /bin/liteweb.elf",    "htm,html",
     "HTML5/CSS3 litehtml browser with HTTPS & downloads", "Браузер HTML5/CSS3 с HTTPS и загрузками"},
    {"cravgstore", "CravgStore",     "Магазин",        "System",   "native", "cravgnative /bin/cravgstore.elf", "capp",
     "Application store & manager over stas",              "Магазин и менеджер приложений поверх stas"},
    {"cravgview",  "Image Viewer",   "Просмотр фото",  "Media",    "native", "cravgnative /bin/cravgview.elf",  "png,jpg,jpeg,gif,webp,bmp",
     "Native PNG/JPEG/GIF/WebP/BMP viewer",                "Просмотрщик PNG/JPEG/GIF/WebP/BMP"},
    {"cravgmedia", "Media Player",   "Медиаплеер",     "Media",    "native", "cravgnative /bin/cravgmedia.elf", "mp3,ogg,wav,mpg,mpeg,cva",
     "Native MP3/OGG/WAV/MPEG-1/CVA1 player",              "Аудио и видео плеер MP3/OGG/WAV/MPEG-1/CVA1"},
    {"cravgemu",   "CHIP-8 Emu",     "Эмулятор CHIP-8","Games",    "native", "cravgnative /bin/cravgemu.elf",   "ch8,c8",
     "CHIP-8 emulator with 60 FPS timer & PCM audio",      "Эмулятор CHIP-8 (60 FPS, PCM-звук, игры)"},
    {"cravgwasm",  "WASM Sandbox",   "WASM Песочница", "Dev",      "wasm",   "cravgnative /bin/cravgwasm.elf",  "wasm",
     "Sandboxed WebAssembly MVP app runner",               "Безопасный запуск WebAssembly (.wasm) программ"},
    {"cravgterm",  "Terminal",       "Терминал",       "System",   "lua",    "cravgterm",                       "",
     "Shell terminal with clipboard and GUI commands",     "Терминал с буфером обмена и командами"},
    {"cravgfm",    "File Manager",   "Файлы",          "System",   "lua",    "cravgfm",                         "",
     "Two-pane file manager with previews & associations", "Файловый менеджер с предпросмотром"},
    {"cravgedit",  "Text Editor",    "Редактор",       "Tools",    "lua",    "cravgedit",                       "txt,md,ini,xml,lua,c,cpp,h,rs,zig,json,csv,log,cfg",
     "Multi-line text & config editor",                    "Текстовый редактор и правка конфигов"},
    {"cravgpaint", "CravgPaint",     "Рисовалка",      "Media",    "lua",    "cravgpaint",                      "",
     "16-color indexed BMP paint tool",                    "Простой редактор рисунков BMP"},
    {"cravgtask",  "Task Manager",   "Диспетчер",      "System",   "lua",    "cravgtask",                       "",
     "Memory, FPS and freeze/spike monitor",               "Монитор памяти, FPS и фризов"},
    {"cravgconf",  "Settings",       "Настройки",      "System",   "lua",    "cravgconf",                       "",
     "Themes, wallpapers, configs and EN/RU language",     "Темы, обои, конфиги и язык интерфейса"},
    {"cravginst",  "OS Installer",   "Установщик ОС",  "System",   "lua",    "cravginst",                       "",
     "Disk partition & CravgFS v3 installer",              "Установка CravgOS на диск (CravgFS v3)"},
    {"cravgcanvas","Canvas WM",      "Холст WM",       "System",   "lua",    "cravgterm wm set cravgcanvas",    "",
     "Infinite 2D zoomable canvas Window Manager",         "Оконный менеджер бесконечного холста с зумом"},
    {"sdl2_game",  "SDL2 Breakout",  "SDL2 Арканоид",  "Games",    "native", "cravgterm lxrun /bin/sdl2_game",  "",
     "Dynamic Linux ELF64 game (libSDL2 + .so)",           "Динамическая Linux ELF64 игра (libSDL2 + .so)"},
    {"gl_ddnet",   "DDNet GL Demo",  "DDNet GL Демо",  "Games",    "native", "cravgterm lxrun /bin/gl_ddnet_demo", "",
     "OpenGL 2D DDNet-style demo (libGL.so.1 + SDL2)",     "OpenGL 2D демо в стиле DDNet (libGL.so.1 + SDL2)"},
    {"ddnet_srv",  "DDNet-Server",   "DDNet-Сервер",   "Games",    "native", "cravgterm lxrun /opt/ddnet/ddnet_server -f /opt/ddnet/cravg_demo.cfg", "",
     "Real unmodified Linux x86_64 DDNet-Server 20.3",     "Настоящий немодифицированный Linux DDNet-Server 20.3"},
    {"kvak",       "Kvak Game",      "Игра Квак",      "Games",    "lua",    "kvak",                            "",
     "Frog platformer on the GLYPHE engine",               "Платформер-лягушка на движке GLYPHE"},
    {"nightshift", "Nightshift",     "Ночная смена",   "Games",    "lua",    "nightshift",                      "",
     "One-hit-kill ASCII action (Hotline Miami style)",    "ASCII-экшен в стиле Hotline Miami (GLYPHE)"},
    {"blockfire",  "Blockfire",      "Блокфайр",       "Games",    "lua",    "blockfire",                       "",
     "8-way top-down ASCII city shooter (GLYPHE)",         "8-направленный городской шутер (GLYPHE)"},
    {"tetris",     "Tetris",         "Тетрис",         "Games",    "lua",    "cravgterm tetris",                "",
     "Classic falling blocks arcade game",                 "Классический Тетрис"},
    {"luaide",     "Lua IDE",        "Lua IDE",        "Dev",      "lua",    "cravgterm luaide",                "",
     "Lua script editor, highlighter and REPL",            "Среда разработки Lua с подсветкой и REPL"},
    {"calendar",   "Calendar",       "Календарь",      "Tools",    "lua",    "cravgterm calendar",              "",
     "Interactive monthly calendar",                       "Интерактивный календарь"},
    {"demo",       "Native Demo",    "Нативное демо",  "Dev",      "native", "cravgnative /bin/demo.elf",       "",
     "ABI native C++ bouncing graphics demo",              "Демо нативного C++ ELF64 приложения"},
};

static int capp_is_installed_id(const char *id, const char *type, const char *exec) {
    if (capp_eq(type, "native") || capp_eq(type, "wasm")) {
        /* Ищем любой аргумент-путь вида /bin/... в командной строке exec (например, "cravgnative /bin/..." или "cravgterm lxrun /bin/...") */
        const char *p = exec;
        while (*p) {
            while (*p == ' ') p++;
            if (!*p) break;
            if (p[0] == '/') {
                char binp[96]; int bi = 0;
                while (*p && *p != ' ' && bi < (int)sizeof binp - 1) binp[bi++] = *p++;
                binp[bi] = 0;
                if (fs_resolve(binp) >= 0) return 1;
#ifdef CAPP_ISO_EXISTS
                if (CAPP_ISO_EXISTS(binp)) return 1;
#endif
            } else {
                while (*p && *p != ' ') p++;
            }
        }
        char mp[64]; int k = 0; mp[0] = 0;
        capp_apnd(mp, &k, (int)sizeof mp, "/apps/");
        capp_apnd(mp, &k, (int)sizeof mp, id);
        capp_apnd(mp, &k, (int)sizeof mp, "/app.ini");
        return fs_resolve(mp) >= 0 ? 1 : 0;
    }
    char lp[64]; int k = 0; lp[0] = 0;
    capp_apnd(lp, &k, (int)sizeof lp, "/apps/");
    capp_apnd(lp, &k, (int)sizeof lp, id);
    return fs_resolve(lp) >= 0 ? 1 : 0;
}

static int capp_ext_match(const char *ext_list, const char *ext) {
    if (!ext_list || !ext_list[0] || !ext || !ext[0]) return 0;
    const char *p = ext_list;
    while (*p) {
        char tok[16]; int n = 0;
        while (*p && *p != ',' && n < (int)sizeof tok - 1) tok[n++] = *p++;
        tok[n] = 0;
        if (*p == ',') p++;
        if (capp_ieq(tok, ext)) return 1;
    }
    return 0;
}

static int capp_resolve_assoc(const char *filepath, char *cmd_out, int cap) {
    if (!filepath || !cmd_out || cap <= 0) return 0;
    cmd_out[0] = 0;
    int flen = capp_slen(filepath);
    const char *ext = 0;
    for (int i = flen - 1; i >= 0; i--) {
        if (filepath[i] == '/') break;
        if (filepath[i] == '.') { ext = filepath + i + 1; break; }
    }
    if (!ext || !ext[0]) return 0;

    /* 1. Проверяем пользовательские манифесты /apps/<dir>/app.ini */
    int apps_d = fs_resolve("/apps");
    if (apps_d >= 0 && fsn[apps_d].dir) {
        for (int i = 0; i < FS_MAXN; i++) {
            if (!fsn[i].used || !fsn[i].dir || fsn[i].parent != apps_d) continue;
            char mp[80]; int mp_p = 0; mp[0] = 0;
            capp_apnd(mp, &mp_p, (int)sizeof mp, "/apps/");
            capp_apnd(mp, &mp_p, (int)sizeof mp, fsn[i].name);
            capp_apnd(mp, &mp_p, (int)sizeof mp, "/app.ini");
            int mf = fs_resolve(mp);
            if (mf >= 0 && !fsn[mf].dir && fsdata[mf]) {
                struct capp_manifest m;
                capp_parse_ini(fsn[i].name, (const char *)fsdata[mf], fsn[mf].size, &m);
                if (m.exec[0] && capp_ext_match(m.ext, ext)) {
                    int cp = 0;
                    capp_apnd(cmd_out, &cp, cap, m.exec);
                    capp_apnd(cmd_out, &cp, cap, " ");
                    capp_apnd(cmd_out, &cp, cap, filepath);
                    return 1;
                }
            }
        }
    }

    /* 2. Проверяем встроенный реестр */
    for (unsigned i = 0; i < sizeof CAPP_BUILTINS / sizeof CAPP_BUILTINS[0]; i++) {
        if (capp_ext_match(CAPP_BUILTINS[i].ext, ext)) {
            int cp = 0;
            capp_apnd(cmd_out, &cp, cap, CAPP_BUILTINS[i].exec);
            capp_apnd(cmd_out, &cp, cap, " ");
            capp_apnd(cmd_out, &cp, cap, filepath);
            return 1;
        }
    }
    return 0;
}

/* Выгружает весь каталог в TSV для CravgStore и WM:
 * id\tname\tname_ru\tcat\ttype\tinstalled\texec\text\tdesc\tdesc_ru\n */
static int capp_list_tsv(char *out, int cap) {
    if (!out || cap <= 1) return 0;
    int pos = 0; out[0] = 0;
    /* 1. Встроенные и каталожные приложения */
    for (unsigned i = 0; i < sizeof CAPP_BUILTINS / sizeof CAPP_BUILTINS[0]; i++) {
        const struct capp_builtin *b = &CAPP_BUILTINS[i];
        int inst = capp_is_installed_id(b->id, b->type, b->exec);
        capp_apnd(out, &pos, cap, b->id);      capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->name);    capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->name_ru); capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->cat);     capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->type);    capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, inst ? "1" : "0"); capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->exec);    capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->ext);     capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->desc);    capp_apnd(out, &pos, cap, "\t");
        capp_apnd(out, &pos, cap, b->desc_ru); capp_apnd(out, &pos, cap, "\n");
    }
    /* 2. Сторонние установленные .capp с /apps/<id>/app.ini */
    int apps_d = fs_resolve("/apps");
    if (apps_d >= 0 && fsn[apps_d].dir) {
        for (int i = 0; i < FS_MAXN; i++) {
            if (!fsn[i].used || !fsn[i].dir || fsn[i].parent != apps_d) continue;
            int dup = 0;
            for (unsigned k = 0; k < sizeof CAPP_BUILTINS / sizeof CAPP_BUILTINS[0]; k++)
                if (capp_eq(fsn[i].name, CAPP_BUILTINS[k].id)) { dup = 1; break; }
            if (dup) continue;
            char mp[80]; int mp_p = 0; mp[0] = 0;
            capp_apnd(mp, &mp_p, (int)sizeof mp, "/apps/");
            capp_apnd(mp, &mp_p, (int)sizeof mp, fsn[i].name);
            capp_apnd(mp, &mp_p, (int)sizeof mp, "/app.ini");
            int mf = fs_resolve(mp);
            if (mf < 0 || fsn[mf].dir || !fsdata[mf]) continue;
            struct capp_manifest m;
            capp_parse_ini(fsn[i].name, (const char *)fsdata[mf], fsn[mf].size, &m);
            capp_apnd(out, &pos, cap, m.id);      capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.name);    capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.name_ru); capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.cat);     capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.type);    capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, "1\t");
            capp_apnd(out, &pos, cap, m.exec);    capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.ext);     capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.desc);    capp_apnd(out, &pos, cap, "\t");
            capp_apnd(out, &pos, cap, m.desc_ru); capp_apnd(out, &pos, cap, "\n");
        }
    }
    return pos;
}

#endif
