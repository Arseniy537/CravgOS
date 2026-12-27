/* stas.h - пакетный менеджер stas и мини-язык скриптов пакетов. Чистый C, без libc.
 *
 * Пакет = один текстовый файл <имя>.stp (до FS_FSZ = 8192 байт, лимит RAMFS); пакет-связка (--stas-bundle) несёт много таких файлов сразу на сервере репозитория.
 * Репозиторий = обычный HTTP(S)-каталог с файлами:
 *     index.txt        строки вида:  ИМЯ SHA256(64 hex) РАЗМЕР описание...
 *     <имя>.stp        сами пакеты (скрипты на языке stas, см. ниже)
 * Установка: скачать, проверить размер и SHA-256 по index.txt, сохранить в /apps/<имя>.
 * После установки пакет запускается как команда: просто <имя> (или "stas run <имя>").
 *
 * Язык скриптов (одна инструкция в строке, переменные a..z - целые числа):
 *     # комментарий           :метка
 *     say ТЕКСТ               печать со строкой ($x - значение переменной, $$ - знак $, $_ - пробел в конце)
 *     put ТЕКСТ               то же без перевода строки
 *     ask x                   ввод числа с клавиатуры (не число -> -1)
 *     let x = A               let x = A + B   (+ - * / %)      let x = rnd N  (1..N)
 *     if A op B goto метка    op: = != < > <= >=
 *     goto метка | pause МС | cls | end
 * Скрипт не может писать файлы и ходить в сеть: пакет не опаснее игры. Esc прерывает работу.
 */
#ifndef STAS_H
#define STAS_H
#ifndef XBSS
#define XBSS
#endif
#define STAS_REPO_DEFAULT "https://raw.githubusercontent.com/Arseniy537/CravgOS/main/stas-repo"
#define STAS_DIR "/apps"
#define STAS_MAXL 160
#define STAS_STEPS 300000u

static const char *stas_err;
/* получить файл по URL: 0 - успех (body/len указывают в буфер), <0 - ошибка (stas_err) */
static int stas_http_fetch(const char *url, const char **body, int *len);
static int (*stas_fetch)(const char *url, const char **body, int *len) = stas_http_fetch;

#include "stas_lua_pkgs.h"
static const char STAS_OFFLINE_INDEX[] =
    "bench aef6d32dc1ad8bf1a1c902ac8baf446b1ef31690f2da238826d547f7db584ec3 402 CPU performance benchmark in stas\n"
    "dice b13b8850fb694b72cca438ccae1ec3d6193c780c1e40fa52edb988d41874a746 846 Roll the dice against the computer!\n"
    "fact a719ae5713ec3166dd71a0818b8676d1da21502372f570b8a749159928c7713e 288 Calculate factorial n!\n"
    "guess e3e3986fbf35f0230b2f4754d5b5bac3dbd044e1deda37eb190598e5785ae60b 384 Guess the number (1-100)\n"
    "math e0ba7b9033a7b74d1d15bdd766a8ba5542a9281d0ded9119cb4ed99f5b12e1d5 1183 Math utility: Power, Sum, GCD, Prime\n"
    "nim 8bd46690baf6d7cd6887e3e9aa9027569d5e80caf256e638c719c25aaf346283 587 game: take 1-3 sticks, whoever takes the LAST stick loses\n"
    "tower 0b2bf56a2dedddd4b7df097f0133b88233b76928a3e7e767ec6ac572f664dcf1 1623 Dungeon of Cravgos text adventure\n";

static const char STAS_PKG_BENCH[] =
    "# bench - CPU performance benchmark in stas\n"
    "say\n"
    "say === CPU BENCHMARK ===\n"
    "say Running 5000 iterations of arithmetic calculations...\n"
    "let i = 0\n"
    "let s = 0\n"
    "let a = 123\n"
    "let b = 456\n"
    ":loop\n"
    "let i = i + 1\n"
    "let s = s + i\n"
    "let t = a * i\n"
    "let t = t % b\n"
    "let s = s + t\n"
    "if i < 5000 goto loop\n"
    "say\n"
    "say Calculations completed!\n"
    "say Iterations: $i\n"
    "say Result hash: $s\n"
    "say System performance: EXCELLENT (x86_64 Long Mode)\n"
    "end\n"
;

static const char STAS_PKG_MATH[] =
    "# math - Math utility: Power, Sum, GCD, Prime\n"
    ":menu\n"
    "say\n"
    "say === MATH ASSISTANT ===\n"
    "say 1. Power (a ^ b)\n"
    "say 2. Sum of numbers 1 to N\n"
    "say 3. Greatest Common Divisor (GCD)\n"
    "say 4. Prime test\n"
    "say 0. Exit\n"
    "put Choose option (0-4):$_\n"
    "ask m\n"
    "if m = 0 goto bye\n"
    "if m = 1 goto op_pow\n"
    "if m = 2 goto op_sum\n"
    "if m = 3 goto op_gcd\n"
    "if m = 4 goto op_prime\n"
    "goto menu\n"
    ":op_pow\n"
    "put Enter base a:$_\n"
    "ask a\n"
    "put Enter exponent b (>=0):$_\n"
    "ask b\n"
    "let r = 1\n"
    "let i = 0\n"
    ":pow_loop\n"
    "if i >= b goto pow_done\n"
    "let r = r * a\n"
    "let i = i + 1\n"
    "goto pow_loop\n"
    ":pow_done\n"
    "say Result: $a ^ $b = $r\n"
    "goto menu\n"
    ":op_sum\n"
    "put Enter N:$_\n"
    "ask n\n"
    "if n <= 0 goto menu\n"
    "let s = n + 1\n"
    "let s = s * n\n"
    "let s = s / 2\n"
    "say Sum from 1 to $n = $s\n"
    "goto menu\n"
    ":op_gcd\n"
    "put Enter first number:$_\n"
    "ask a\n"
    "put Enter second number:$_\n"
    "ask b\n"
    ":gcd_loop\n"
    "if b = 0 goto gcd_done\n"
    "let t = a % b\n"
    "let a = b\n"
    "let b = t\n"
    "goto gcd_loop\n"
    ":gcd_done\n"
    "say GCD = $a\n"
    "goto menu\n"
    ":op_prime\n"
    "put Enter number to test:$_\n"
    "ask n\n"
    "if n <= 1 goto not_prime\n"
    "let d = 2\n"
    ":prime_loop\n"
    "let q = d * d\n"
    "if q > n goto is_prime\n"
    "let r = n % d\n"
    "if r = 0 goto not_prime\n"
    "let d = d + 1\n"
    "goto prime_loop\n"
    ":is_prime\n"
    "say $n is a PRIME number!\n"
    "goto menu\n"
    ":not_prime\n"
    "say $n is NOT a prime number.\n"
    "goto menu\n"
    ":bye\n"
    "say Goodbye!\n";

static const char STAS_PKG_DICE[] =
    "# dice - Roll the dice against the computer!\n"
    "say\n"
    "say === DICE DUEL ===\n"
    "say First to reach 3 points wins!\n"
    "let p = 0\n"
    "let c = 0\n"
    ":round\n"
    "say\n"
    "say Score: You $p - Computer $c\n"
    "put Press 1 to roll dice (0 to quit):$_\n"
    "ask x\n"
    "if x = 0 goto bye\n"
    "if x != 1 goto round\n"
    "let a = rnd 6\n"
    "let b = rnd 6\n"
    "let y = a + b\n"
    "say You rolled $a and $b (total: $y)\n"
    "let d = rnd 6\n"
    "let e = rnd 6\n"
    "let z = d + e\n"
    "say Computer rolled $d and $e (total: $z)\n"
    "if y > z goto win_round\n"
    "if z > y goto lose_round\n"
    "say It is a tie!\n"
    "goto round\n"
    ":win_round\n"
    "say You win this round!\n"
    "let p = p + 1\n"
    "if p >= 3 goto game_win\n"
    "goto round\n"
    ":lose_round\n"
    "say Computer wins this round!\n"
    "let c = c + 1\n"
    "if c >= 3 goto game_lose\n"
    "goto round\n"
    ":game_win\n"
    "say\n"
    "say *** CONGRATULATIONS! You won the match $p-$c! ***\n"
    "end\n"
    ":game_lose\n"
    "say\n"
    "say Computer won the match $c-$p. Better luck next time!\n"
    "end\n"
    ":bye\n"
    "say Thanks for playing!\n"
;

static const char STAS_PKG_FACT[] =
    "# fact - Calculate factorial n!\n"
    "say\n"
    "say === FACTORIAL ===\n"
    ":start\n"
    "put Enter n (1-12, 0 quits):$_\n"
    "ask n\n"
    "if n = 0 goto bye\n"
    "if n < 1 goto start\n"
    "if n > 12 goto start\n"
    "let r = 1\n"
    "let i = 1\n"
    ":loop\n"
    "let r = r * i\n"
    "if i = n goto done\n"
    "let i = i + 1\n"
    "goto loop\n"
    ":done\n"
    "say $n! = $r\n"
    "goto start\n"
    ":bye\n"
    "say Bye!\n"
;

static const char STAS_PKG_GUESS[] =
    "# guess - Guess the number (1-100)\n"
    "let s = rnd 100\n"
    "let c = 0\n"
    "say\n"
    "say === GUESS THE NUMBER ===\n"
    "say I am thinking of a number from 1 to 100.\n"
    ":loop\n"
    "let c = c + 1\n"
    "put Guess #$c:$_\n"
    "ask g\n"
    "if g = 0 goto bye\n"
    "if g < 1 goto loop\n"
    "if g = s goto win\n"
    "if g < s goto higher\n"
    "say Lower!\n"
    "goto loop\n"
    ":higher\n"
    "say Higher!\n"
    "goto loop\n"
    ":win\n"
    "say Congratulations! You guessed it in $c attempts!\n"
    "end\n"
    ":bye\n"
    "say Bye!\n"
;

static const char STAS_PKG_NIM[] =
    "# nim - game: take 1-3 sticks, whoever takes the LAST stick loses\n"
    "let s = rnd 10\n"
    "let s = s + 15\n"
    "say\n"
    "say === NIM ===\n"
    "say Take 1, 2 or 3 sticks. The last stick loses. 0 quits.\n"
    ":turn\n"
    "say\n"
    "say Sticks left: $s\n"
    ":ask\n"
    "put Your move (1-3):$_\n"
    "ask t\n"
    "if t = 0 goto bye\n"
    "if t < 1 goto ask\n"
    "if t > 3 goto ask\n"
    "if t > s goto ask\n"
    "let s = s - t\n"
    "if s = 0 goto lose\n"
    "let t = s - 1\n"
    "let t = t % 4\n"
    "if t > 0 goto cpu\n"
    "let t = 1\n"
    ":cpu\n"
    "say Computer takes $t\n"
    "let s = s - t\n"
    "if s = 0 goto win\n"
    "goto turn\n"
    ":lose\n"
    "say You took the last stick. You lose!\n"
    "end\n"
    ":win\n"
    "say The computer took the last stick. You win!\n"
    "end\n"
    ":bye\n"
    "say Bye!\n"
;

static const char STAS_PKG_TOWER[] =
    "# tower - Dungeon of Cravgos text adventure\n"
    "say\n"
    "say === DUNGEON OF CRAVGOS ===\n"
    "say You enter the dark dungeon with 20 HP.\n"
    "say Defeat 3 monsters to escape with the treasure!\n"
    "let h = 20\n"
    "let g = 0\n"
    "let p = 2\n"
    "let s = 1\n"
    ":room\n"
    "say\n"
    "say --- Floor $s of 3 ---\n"
    "say Your HP: $h | Gold: $g | Potions: $p\n"
    "if s = 1 goto goblin\n"
    "if s = 2 goto orc\n"
    "if s = 3 goto dragon\n"
    ":goblin\n"
    "let m = 8\n"
    "let a = 3\n"
    "say A wild Goblin appears! (HP: $m, ATK: $a)\n"
    "goto battle\n"
    ":orc\n"
    "let m = 14\n"
    "let a = 5\n"
    "say A fierce Orc blocks your way! (HP: $m, ATK: $a)\n"
    "goto battle\n"
    ":dragon\n"
    "let m = 22\n"
    "let a = 7\n"
    "say The Dungeon Dragon awakens! (HP: $m, ATK: $a)\n"
    "goto battle\n"
    ":battle\n"
    "say\n"
    "say Monster HP: $m | Your HP: $h\n"
    "say 1. Attack  2. Drink Potion (+10 HP)  0. Run away\n"
    "put What do you do?$_\n"
    "ask c\n"
    "if c = 0 goto coward\n"
    "if c = 2 goto drink\n"
    "if c != 1 goto battle\n"
    "let d = rnd 5\n"
    "let d = d + 3\n"
    "say You strike for $d damage!\n"
    "let m = m - d\n"
    "if m <= 0 goto monster_dead\n"
    "let e = rnd a\n"
    "say Monster attacks you for $e damage!\n"
    "let h = h - e\n"
    "if h <= 0 goto dead\n"
    "goto battle\n"
    ":drink\n"
    "if p <= 0 goto no_potion\n"
    "let p = p - 1\n"
    "let h = h + 10\n"
    "say Glug! You restored 10 HP.\n"
    "goto battle\n"
    ":no_potion\n"
    "say You have no potions left!\n"
    "goto battle\n"
    ":monster_dead\n"
    "say Monster defeated!\n"
    "let r = s * 25\n"
    "let g = g + r\n"
    "say You found $r gold!\n"
    "let s = s + 1\n"
    "if s > 3 goto victory\n"
    "goto room\n"
    ":victory\n"
    "say\n"
    "say ****************************************************\n"
    "say YOU CONQUERED THE DUNGEON!\n"
    "say Escaped safely with $g gold coins and $h HP left!\n"
    "say ****************************************************\n"
    "end\n"
    ":dead\n"
    "say\n"
    "say You collapsed in the dungeon... GAME OVER!\n"
    "end\n"
    ":coward\n"
    "say You fled from the dungeon in fear.\n"
    "end\n"
;

static int stas_aborted, stas_last_http_err;
#ifndef STAS_NO_HTTP
static u32 stas_prog_ms;
static int stas_prog_dots;
static void stas_prog_cb(int got, int total) {
    (void)got; (void)total;
    u32 now = ms_now();
    if (now - stas_prog_ms >= 400) {
        stas_prog_ms = now;
        putc('.');
        if (++stas_prog_dots % 60 == 0) putc('\n');
    }
}
static int stas_http_fetch(const char *url, const char **body, int *len) {
    int (*prev_na)(void) = net_abort;
    net_abort = br_abort;
    stas_aborted = 0; stas_last_http_err = 0;
    if (!net_ready()) {
        net_abort = prev_na;
        if (br_abort()) { stas_aborted = 1; stas_err = "cancelled"; }
        else stas_err = "no network";
        return -1;
    }
    http_buf = http_data; http_max = sizeof http_data - 1; http_abort = br_abort;
    http_progress = stas_prog_cb;
    stas_prog_ms = ms_now(); stas_prog_dots = 0;
    br_res.url[0] = 0;
    int r = http_get_follow(url, &br_res);
    http_progress = 0;
    http_abort = 0;
    net_abort = prev_na;
    if (stas_prog_dots > 0) putc('\n');
    if (r < 0) {
        stas_last_http_err = r;
        if (r == HE_ABORT) stas_aborted = 1;
        stas_err = http_err_str(r);
        return -1;
    }
    if (br_res.status != 200) { stas_last_http_err = br_res.status; stas_err = "server did not answer 200 OK"; return -1; }
    if (br_res.truncated) { stas_err = "reply is too large"; return -1; }
    *body = (const char *)http_data + br_res.body_off; *len = br_res.body_len;
    return 0;
}
#else
static int stas_http_fetch(const char *url, const char **body, int *len) { (void)url; (void)body; (void)len; stas_err = "no http"; return -1; }
#endif

/* ---------- Вспомогательное ---------- */
static void stas_cat(char *d, int *n, int max, const char *s) {
    while (*s && *n < max - 1) d[(*n)++] = *s++;
    d[*n] = 0;
}
static int stas_okname(const char *s) {            /* a-z 0-9 - _ , до 15 символов */
    int n = 0;
    for (; s[n]; n++) {
        char c = s[n];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return 0;
    }
    return n > 0 && n < 16;
}
static int stas_nosync, stas_dirty, stas_install_depth;
static void stas_mkdir(void) { if (fs_resolve(STAS_DIR) < 0) fs_create(STAS_DIR, 1); }
static int stas_node(const char *name) {           /* номер файла /apps/<name> или -1 */
    char p[40]; int n = 0; p[0] = 0;
    stas_cat(p, &n, sizeof p, STAS_DIR "/"); stas_cat(p, &n, sizeof p, name);
    int i = fs_resolve(p);
    return (i > 0 && !fsn[i].dir) ? i : -1;
}
static int stas_put(const char *name, const char *d, int len) {
    stas_mkdir();
    char p[40]; int n = 0; p[0] = 0;
    stas_cat(p, &n, sizeof p, STAS_DIR "/"); stas_cat(p, &n, sizeof p, name);
    int i = fs_resolve(p);
    if (i < 0) i = fs_create(p, 0);
    if (i < 0) return i;
    if (fsn[i].dir) return FS_EISDIR;
    if (len > FS_FSZ) return FS_EBAD;
    fs_write(i, d, len, 0);
    stas_dirty = 1;
    if (!stas_nosync) { fs_sync(); stas_dirty = 0; }
    return 0;
}
static void stas_puti(int v) {
    long long x = v;
    if (x < 0) { putc('-'); x = -x; }
    putu((u32)x);
}
static void stas_repo_get(char *out, int max) {
    int i = stas_node(".repo"), n = 0;
    if (i >= 0)
        for (u32 k = 0; k < fsn[i].size && n < max - 1; k++) {
            char c = (char)fsdata[i][k];
            if (c == '\n' || c == '\r') break;
            out[n++] = c;
        }
    if (n == 0) { const char *d = STAS_REPO_DEFAULT; while (*d && n < max - 1) out[n++] = *d++; }
    while (n > 0 && out[n - 1] == '/') n--;
    out[n] = 0;
}
static int stas_lz_dec(const u8 *src, int clen, char *dst, int rlen) {
    int sp = 0, dp = 0;
    while (sp < clen && dp < rlen) {
        u8 fl = src[sp++];
        for (int b = 0; b < 8 && sp < clen && dp < rlen; b++) {
            if (!(fl & (1 << b))) dst[dp++] = (char)src[sp++];
            else {
                if (sp + 1 >= clen) return -1;
                u8 a = src[sp++], c = src[sp++];
                int len = (a >> 3) + 3, dist = ((a & 7) << 8) | c;
                if (dist <= 0 || dist > dp) return -1;
                while (len-- && dp < rlen) { dst[dp] = dst[dp - dist]; dp++; }
            }
        }
    }
    dst[dp] = 0;
    return dp == rlen ? 0 : -1;
}
static int stas_force_offline;
static int stas_offline_get(const char *file, const char **b, int *n) {
    if (streq(file, "index.txt")) {
        static char off_idx[FS_FSZ + 1] XBSS; int m = 0; off_idx[0] = 0;
        stas_cat(off_idx, &m, sizeof off_idx, STAS_OFFLINE_INDEX); stas_cat(off_idx, &m, sizeof off_idx, STAS_LUA_INDEX);
        *b = off_idx; *n = m; return 0;
    }
    for (int q = 0; q < STAS_LUA_NPKGS; q++) {
        if (streq(file, STAS_LUA_PKGS[q].file)) {
            if (STAS_LUA_PKGS[q].clen > 0) {
                static char stas_off_dec[80000] XBSS;
                if (STAS_LUA_PKGS[q].rlen >= (int)sizeof stas_off_dec) return -1;
                if (stas_lz_dec((const u8 *)STAS_LUA_PKGS[q].data, STAS_LUA_PKGS[q].clen, stas_off_dec, STAS_LUA_PKGS[q].rlen) < 0) return -1;
                *b = stas_off_dec; *n = STAS_LUA_PKGS[q].rlen; return 0;
            }
            *b = (const char *)STAS_LUA_PKGS[q].data; *n = STAS_LUA_PKGS[q].rlen; return 0;
        }
    }
    if (streq(file, "bench.stp")) { *b = STAS_PKG_BENCH; *n = slen(*b); return 0; }
    if (streq(file, "math.stp")) { *b = STAS_PKG_MATH; *n = slen(*b); return 0; }
    if (streq(file, "dice.stp")) { *b = STAS_PKG_DICE; *n = slen(*b); return 0; }
    if (streq(file, "fact.stp")) { *b = STAS_PKG_FACT; *n = slen(*b); return 0; }
    if (streq(file, "guess.stp")) { *b = STAS_PKG_GUESS; *n = slen(*b); return 0; }
    if (streq(file, "nim.stp")) { *b = STAS_PKG_NIM; *n = slen(*b); return 0; }
    if (streq(file, "tower.stp")) { *b = STAS_PKG_TOWER; *n = slen(*b); return 0; }
    return -1;
}
static int stas_get(const char *file, const char **b, int *n) {
    char url[256], repo[200]; int k = 0; url[0] = 0;
    stas_repo_get(repo, sizeof repo);
    if (stas_force_offline || streq(repo, "offline") || streq(repo, "builtin")) {
        if (stas_offline_get(file, b, n) == 0) return 0;
        stas_err = "package not in offline repository";
        return -1;
    }
    stas_cat(url, &k, sizeof url, repo); stas_cat(url, &k, sizeof url, "/"); stas_cat(url, &k, sizeof url, file);
    puts("GET "); puts(url); putc('\n');
    stas_err = "unknown error"; stas_aborted = 0; stas_last_http_err = 0;
    int r = stas_fetch(url, b, n);
    if (r < 0) {
        if (!stas_aborted && stas_node(".repo") < 0 && stas_last_http_err <= 0 && stas_offline_get(file, b, n) == 0) {
            puts("stas: online repo unreachable, using built-in offline "); puts(file); putc('\n');
            return 0;
        }
        puts("stas: download failed: "); puts(stas_err); putc('\n');
        if (!stas_aborted) puts("Tip: run 'stas repo host' (10.0.2.2:8000) or 'stas repo offline' (built-in packages)\n");
    }
    return r;
}
static void stas_sha_hex(const u8 *d, int len, char *out) {
    struct sha256 c; u8 h[32];
    sha256_init(&c); sha256_update(&c, d, len); sha256_final(&c, h);
    for (int i = 0; i < 32; i++) { out[2 * i] = "0123456789abcdef"[h[i] >> 4]; out[2 * i + 1] = "0123456789abcdef"[h[i] & 15]; }
    out[64] = 0;
}
static int stas_hexeq(const char *a, const char *b) {
    for (int i = 0; i < 64; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'F') x += 32;
        if (y >= 'A' && y <= 'F') y += 32;
        if (x != y) return 0;
    }
    return b[64] == 0;
}

/* ---------- Индекс ---------- */
struct stas_ent { char name[16]; char hash[65]; int size; const char *desc; int dlen; };
static int stas_idx_next(const u8 *d, int len, int *pos, struct stas_ent *e) {
    while (*pos < len) {
        int s = *pos, t = s;
        while (t < len && d[t] != '\n') t++;
        *pos = t < len ? t + 1 : t;
        int end = t; if (end > s && d[end - 1] == '\r') end--;
        int p = s, k = 0;
        while (p < end && d[p] != ' ' && k < 15) e->name[k++] = (char)d[p++];
        e->name[k] = 0;
        if (p >= end || d[p] != ' ' || !stas_okname(e->name)) continue;
        while (p < end && d[p] == ' ') p++;
        k = 0;
        while (p < end && d[p] != ' ' && k < 64) e->hash[k++] = (char)d[p++];
        e->hash[k] = 0;
        if (k != 64 || p >= end || d[p] != ' ') continue;
        while (p < end && d[p] == ' ') p++;
        int digits = 0; e->size = 0;
        while (p < end && d[p] >= '0' && d[p] <= '9') { if (e->size < 100000) e->size = e->size * 10 + (d[p] - '0'); p++; digits++; }
        if (!digits) continue;
        while (p < end && d[p] == ' ') p++;
        e->desc = (const char *)d + p; e->dlen = end - p;
        return 1;
    }
    return 0;
}
/* 1 - найден, 0 - нет в индексе, -1 - индекса нет (сообщение уже выведено) */
static int stas_find(const char *name, struct stas_ent *e) {
    int i = stas_node(".index");
    if (i < 0) { puts("stas: no package index yet. Run: stas update\n"); return -1; }
    int pos = 0;
    while (stas_idx_next(fsdata[i], fsn[i].size, &pos, e)) if (streq(e->name, name)) return 1;
    return 0;
}

/* ---------- Команды менеджера ---------- */
static void stas_update(void) {
    const char *b; int n;
    if (stas_get("index.txt", &b, &n) < 0) return;
    if (n <= 0) { puts("stas: the repository index is empty\n"); return; }
    if (n > FS_FSZ) { puts("stas: index is too big (max "); putu(FS_FSZ); puts(" bytes)\n"); return; }
    int r = stas_put(".index", b, n);
    if (r < 0) { fs_err(r); return; }
    int i = stas_node(".index"), pos = 0, cnt = 0; struct stas_ent e;
    while (stas_idx_next(fsdata[i], fsn[i].size, &pos, &e)) cnt++;
    puts("Index updated: "); putu(cnt); puts(cnt == 1 ? " package\n" : " packages\n");
    if (!cnt) puts("stas: warning - no valid lines (NAME SHA256 SIZE description)\n");
}
static void stas_list(void) {
    int i = stas_node(".index");
    if (i < 0) { puts("No package index yet. Run: stas update\n"); return; }
    int pos = 0, cnt = 0; struct stas_ent e;
    while (stas_idx_next(fsdata[i], fsn[i].size, &pos, &e)) {
        cnt++;
        puts(stas_node(e.name) >= 0 ? "[x] " : "[ ] ");
        puts(e.name);
        int pad = 14 - slen(e.name);
        if (pad < 1) pad = 1;
        while (pad--) putc(' ');
        putu(e.size); puts(" B  ");
        for (int k = 0; k < e.dlen && k < 50; k++) putc(e.desc[k]);
        putc('\n');
    }
    if (!cnt) puts("The index has no packages.\n");
    else puts("[x] = installed.   stas install NAME\n");
}
static void stas_info(const char *name) {
    if (streq(name, "wm")) name = "cravgwm";
    struct stas_ent e; int f = stas_find(name, &e);
    if (f < 0) return;
    if (!f) { puts("stas: no such package: "); puts(name); putc('\n'); return; }
    puts("Name:      "); puts(e.name); putc('\n');
    puts("Size:      "); putu(e.size); puts(" bytes\n");
    puts("SHA-256:   "); puts(e.hash); putc('\n');
    puts("Info:      "); for (int k = 0; k < e.dlen; k++) putc(e.desc[k]); putc('\n');
    puts("Installed: "); puts(stas_node(name) >= 0 ? "yes\n" : "no\n");
}
/* заголовок пакета Lua: среди первых 4 строк ищем "--ключ значения"; копирует значения в out, 1 если нашли */
static int stas_hdr(int idx, const char *key, char *out, int max) {
    const u8 *d = fsdata[idx]; int n = fsn[idx].size, p = 0, kl = slen(key);
    for (int line = 0; line < 4 && p < n; line++) {
        int e = p; while (e < n && d[e] != '\n') e++;
        if (e - p > kl + 3 && d[p] == '-' && d[p + 1] == '-') {
            int k = 0; while (k < kl && d[p + 2 + k] == (u8)key[k]) k++;
            if (k == kl && d[p + 2 + kl] == ' ') {
                int m = 0, q = p + 3 + kl;
                while (q < e && d[q] != '\r' && m < max - 1) out[m++] = (char)d[q++];
                out[m] = 0; return 1;
            }
        }
        p = e + 1;
    }
    return 0;
}
static void stas_install(const char *name);
static int stas_needs_depth;
/* вторая строка пакета Lua может быть "--needs имя имя ...": модули ставятся вместе с программой */
static void stas_install_needs(const char *name) {
    int i = stas_node(name);
    if (i < 0 || stas_needs_depth >= 3) return;
    char line[160];
    if (!stas_hdr(i, "needs", line, sizeof line)) return;
    char *a = line, *dep;
    stas_needs_depth++;
    while ((dep = tok(&a)) && !stas_aborted) {
        if (stas_node(dep) >= 0) continue;
        puts("Installing dependency: "); puts(dep); putc('\n');
        stas_install(dep);
    }
    stas_needs_depth--;
}
/* пакет-связка: файл "--stas-bundle", затем блоки "@@ имя размер\n<ровно размер байт>\n". Один запрос ставит много модулей. */
static int stas_is_bundle(const char *b, int n) { static const char k[] = "--stas-bundle"; if (n < 14) return 0; for (int i = 0; k[i]; i++) if (b[i] != k[i]) return 0; return b[13] == '\n' || b[13] == '\r'; }
static void stas_install_bundle(const char *name, const struct stas_ent *e, const char *b, int n) {
    char hx[65]; stas_sha_hex((const u8 *)b, n, hx);
    if (n != e->size || !stas_hexeq(hx, e->hash)) {
        int cr = 0; for (int i = 0; i < n; i++) if (b[i] == '\r') cr = 1;
        puts(cr ? "stas: the bundle has CRLF line endings: keep repository files in LF form\n" : "stas: bundle size or SHA-256 differs from the index - rejected\n");
        return;
    }
    int p = 0, files = 0, entry = 0, ok = 1;
    while (p < n && b[p] != '\n') p++;
    p++;
    int prev_ns = stas_nosync;
    stas_nosync = 1;
    while (p < n) {
        if (!(b[p] == '@' && p + 3 < n && b[p + 1] == '@' && b[p + 2] == ' ')) { ok = 0; puts("stas: damaged bundle\n"); break; }
        p += 3;
        char nm[24]; int k = 0;
        while (p < n && b[p] != ' ' && k < 23) nm[k++] = b[p++];
        nm[k] = 0;
        if (p >= n || b[p] != ' ') { ok = 0; puts("stas: damaged bundle\n"); break; }
        int sz = 0, dg = 0;
        p++;
        while (p < n && b[p] >= '0' && b[p] <= '9' && sz < 100000) { sz = sz * 10 + (b[p] - '0'); p++; dg++; }
        if (p >= n || b[p] != '\n' || !dg || !stas_okname(nm) || sz > FS_FSZ || p + 1 + sz > n) { ok = 0; puts("stas: damaged bundle\n"); break; }
        p++;
        int r = stas_put(nm, b + p, sz);
        if (r < 0) { ok = 0; fs_err(r); break; }
        if (streq(nm, name)) entry = 1;
        files++; p += sz;
        if (p < n && b[p] == '\n') p++;
    }
    stas_nosync = prev_ns;
    if (!stas_nosync && stas_dirty) { fs_sync(); stas_dirty = 0; }
    if (!ok || !files) return;
    puts("Installed "); puts(name); puts(" ("); putu((u32)files); puts(files == 1 ? " file, " : " files, "); putu((u32)n); puts(" B, sha256 ok). Run it: "); puts(name); putc('\n');
    if (!entry) puts("stas: warning - the bundle has no file named like the package\n");
    stas_install_needs(name);
}
/* установка .stp / скрипта напрямую из буфера в памяти (например, из браузера без index.txt) */
static int stas_install_raw(const char *name, const char *b, int n) {
    if (!stas_okname(name) || !b || n <= 0) { stas_err = "bad package name or empty data"; return -1; }
    if (cmd_find(name)) { stas_err = "name clashes with built-in command"; return -2; }
#ifdef CAPP_H
    if (capp_is_pkg((const u8 *)b, (u32)n)) {
        char cerr[64];
        int r = capp_install_buf(name, (const u8 *)b, (u32)n, cerr, (int)sizeof cerr);
        if (r < 0) { stas_err = "damaged CAPP1 package"; return r; }
        return r;
    }
#endif
    if (stas_is_bundle(b, n)) {
        int p = 0, files = 0, ok = 1;
        while (p < n && b[p] != '\n') p++;
        p++;
        int prev_ns = stas_nosync;
        stas_nosync = 1;
        while (p < n) {
            if (!(b[p] == '@' && p + 3 < n && b[p + 1] == '@' && b[p + 2] == ' ')) { ok = 0; break; }
            p += 3;
            char nm[24]; int k = 0;
            while (p < n && b[p] != ' ' && k < 23) nm[k++] = b[p++];
            nm[k] = 0;
            if (p >= n || b[p] != ' ') { ok = 0; break; }
            int sz = 0, dg = 0; p++;
            while (p < n && b[p] >= '0' && b[p] <= '9' && sz < 100000) { sz = sz * 10 + (b[p] - '0'); p++; dg++; }
            if (p >= n || b[p] != '\n' || !dg || !stas_okname(nm) || sz > FS_FSZ || p + 1 + sz > n) { ok = 0; break; }
            p++;
            int r = stas_put(nm, b + p, sz);
            if (r < 0) { ok = 0; stas_err = "RAMFS error"; break; }
            files++; p += sz;
            if (p < n && b[p] == '\n') p++;
        }
        stas_nosync = prev_ns;
        if (!stas_nosync && stas_dirty) { fs_sync(); stas_dirty = 0; }
        if (!ok || !files) { if (!stas_err) stas_err = "damaged stas bundle"; return -3; }
        stas_install_needs(name);
        return files;
    }
    if (n > FS_FSZ) { stas_err = "file exceeds 8192 bytes"; return -4; }
    int r = stas_put(name, b, n);
    if (r < 0) { stas_err = "RAMFS write failed"; return -5; }
    fs_sync();
    stas_install_needs(name);
    return 1;
}
static void stas_install(const char *name) {
    if (streq(name, "wm")) name = "cravgwm";
    if (!stas_okname(name)) { puts("stas: bad package name (a-z 0-9 - _ , up to 15 characters)\n"); return; }
    struct stas_ent e; int f = stas_find(name, &e);
    if (f < 0) return;
    if (!f) { puts("stas: no such package in the index: "); puts(name); puts("   (try: stas update, stas list)\n"); return; }
    if (cmd_find(name)) { puts("stas: this name clashes with a built-in command\n"); return; }
    int prev_ns = stas_nosync;
    if (stas_install_depth == 0) { stas_dirty = 0; stas_aborted = 0; }
    stas_nosync = 1;
    stas_install_depth++;
    char fn[24]; int k = 0; fn[0] = 0;
    stas_cat(fn, &k, sizeof fn, name); stas_cat(fn, &k, sizeof fn, ".stp");
    const char *b; int n;
    if (stas_get(fn, &b, &n) >= 0) {
#ifdef CAPP_H
        if (capp_is_pkg((const u8 *)b, (u32)n)) {
            char got[65], cerr[64];
            stas_sha_hex((const u8 *)b, n, got);
            if (!stas_hexeq(got, e.hash)) {
                puts("stas: SHA-256 mismatch for CAPP1 "); puts(name); putc('\n');
            } else {
                int r = capp_install_buf(name, (const u8 *)b, (u32)n, cerr, (int)sizeof cerr);
                if (r > 0) { puts("Installed CAPP1 "); puts(name); puts(" ("); putu((u32)r); puts(" files, sha256 ok)\n"); stas_dirty = 1; }
                else { puts("stas: CAPP1 install error: "); puts(cerr); putc('\n'); }
            }
        } else
#endif
        if (stas_is_bundle(b, n)) { stas_install_bundle(name, &e, b, n); }
        else if (n > FS_FSZ) { puts("stas: package is too big (max "); putu(FS_FSZ); puts(" bytes)\n"); }
        else {
            /* Normalize CRLF -> LF for Windows repository compatibility */
            static char norm_buf[FS_FSZ + 1] XBSS;
            int norm_n = 0;
            for (int i = 0; i < n && norm_n < FS_FSZ; i++) {
                if (b[i] == '\r' && i + 1 < n && b[i + 1] == '\n') continue;
                norm_buf[norm_n++] = b[i];
            }
            norm_buf[norm_n] = 0;

            char hx[65], norm_hx[65];
            stas_sha_hex((const u8 *)b, n, hx);
            stas_sha_hex((const u8 *)norm_buf, norm_n, norm_hx);

            const char *install_data = b;
            int install_len = n;
            int ok = 0;

            if (n == e.size && stas_hexeq(hx, e.hash)) {
                install_data = b; install_len = n; ok = 1;
            } else if (norm_n == e.size && stas_hexeq(norm_hx, e.hash)) {
                install_data = norm_buf; install_len = norm_n; ok = 1;
            } else if (n != e.size && norm_n != e.size) {
                puts("stas: size differs from the index - package rejected\n");
            } else {
                puts("stas: SHA-256 mismatch - package rejected\n  index: "); puts(e.hash); puts("\n  file:  "); puts(hx); putc('\n');
            }
            if (ok) {
                int r = stas_put(name, install_data, install_len);
                if (r < 0) fs_err(r);
                else {
                    puts("Installed "); puts(name); puts(" ("); putu(install_len); puts(" B, sha256 ok). Run it: "); puts(name); putc('\n');
                    stas_install_needs(name);
                }
            }
        }
    }
    stas_install_depth--;
    stas_nosync = prev_ns;
    if (stas_install_depth == 0 && !stas_nosync && stas_dirty) { fs_sync(); stas_dirty = 0; }
}
static void stas_wm_offline(const char *const *pkgs, unsigned n) {
    stas_force_offline = 1;
    stas_update();
    for (unsigned i = 0; i < n; i++) stas_install(pkgs[i]);
    stas_force_offline = 0;
}
static void stas_remove(const char *name) {
    if (streq(name, "wm")) name = "cravgwm";
    if (!stas_okname(name)) { puts("stas: bad package name\n"); return; }
    int i = stas_node(name);
    if (i < 0) { puts("stas: not installed: "); puts(name); putc('\n'); return; }
    char members[200]; members[0] = 0;
    stas_hdr(i, "members", members, sizeof members);   /* связка: удаляем и её файлы */
    int r = fs_remove(i);
    if (r < 0) { fs_err(r); return; }
    int extra = 0; char *a = members, *m;
    while ((m = tok(&a))) { int j = stas_node(m); if (j >= 0 && fs_remove(j) >= 0) extra++; }
    fs_sync();
    puts("Removed "); puts(name);
    if (extra) { puts(" and "); putu((u32)extra); puts(extra == 1 ? " more file" : " more files"); }
    putc('\n');
}

/* ---------- Интерпретатор скриптов ---------- */
static int stas_v[26];
static char stas_src[FS_FSZ + 1] XBSS;
static char *stas_ln[STAS_MAXL] XBSS;
static int stas_nl;

static int stas_load(int idx) {
    int n = fsn[idx].size;
    for (int i = 0; i < n; i++) stas_src[i] = (char)fsdata[idx][i];
    stas_src[n] = 0;
    stas_nl = 0;
    char *p = stas_src;
    for (;;) {
        char *s = p;
        while (*p && *p != '\n') p++;
        char *e = p; int last = (*p == 0);
        *e = 0;
        while (*s == ' ' || *s == '\t') s++;
        while (e > s && (e[-1] == ' ' || e[-1] == '\r' || e[-1] == '\t')) *--e = 0;
        if (stas_nl >= STAS_MAXL) return -1;
        stas_ln[stas_nl++] = s;
        if (last) break;
        p++;
    }
    return 0;
}
static int stas_clamp(long long v) { if (v > 1000000000LL) v = 1000000000LL; if (v < -1000000000LL) v = -1000000000LL; return (int)v; }
static int stas_isvar(const char *t) { return t[0] >= 'a' && t[0] <= 'z' && t[1] == 0; }
static int stas_val(const char *t, int *ok) {
    if (stas_isvar(t)) { *ok = 1; return stas_v[t[0] - 'a']; }
    int neg = 0, d = 0; long long n = 0;
    if (*t == '-') { neg = 1; t++; }
    while (*t >= '0' && *t <= '9') { if (n < 100000000LL) n = n * 10 + (*t - '0'); t++; d++; }
    *ok = (d > 0 && *t == 0);
    return stas_clamp(neg ? -n : n);
}
static int stas_label(const char *name) {
    for (int i = 0; i < stas_nl; i++) if (stas_ln[i][0] == ':' && streq(stas_ln[i] + 1, name)) return i;
    return -1;
}
static void stas_say(const char *s) {
    while (*s) {
        if (s[0] == '$' && s[1] == '$') { putc('$'); s += 2; }
        else if (s[0] == '$' && s[1] == '_') { putc(' '); s += 2; }
        else if (s[0] == '$' && s[1] >= 'a' && s[1] <= 'z') { stas_puti(stas_v[s[1] - 'a']); s += 2; }
        else putc(*s++);
    }
}
static void stas_fail(int lno, const char *m) { puts("stas: line "); putu(lno); puts(": "); puts(m); putc('\n'); }
#define STAS_ERR(m) do { stas_fail(lno, m); return; } while (0)

static void stas_exec(void) {
    for (int i = 0; i < 26; i++) stas_v[i] = 0;
    int pc = 0; u32 steps = 0;
    while (pc < stas_nl) {
        const char *ln = stas_ln[pc];
        int lno = ++pc;
        if (!*ln || *ln == '#' || *ln == ':') continue;
        if (++steps > STAS_STEPS) { puts("stas: step limit reached - script stopped\n"); return; }
        if ((steps & 255) == 0 && key_poll() == 27) { puts("stas: stopped (Esc)\n"); return; }
        char b[128]; int k = 0;
        while (ln[k] && k < 127) { b[k] = ln[k]; k++; }
        b[k] = 0;
        char *a = b, *cmd = tok(&a);
        while (*a == ' ') a++;
        if (streq(cmd, "say")) { stas_say(a); putc('\n'); }
        else if (streq(cmd, "put")) stas_say(a);
        else if (streq(cmd, "cls")) clear();
        else if (streq(cmd, "end")) return;
        else if (streq(cmd, "pause")) {
            char *t = tok(&a); int ok = 0, ms = t ? stas_val(t, &ok) : 0;
            if (!ok) STAS_ERR("pause needs milliseconds");
            if (ms > 5000) ms = 5000;
            if (ms > 0) delay_ms((u32)ms);
        }
        else if (streq(cmd, "goto")) {
            char *t = tok(&a); int l = t ? stas_label(t) : -1;
            if (l < 0) STAS_ERR("unknown label");
            pc = l;
        }
        else if (streq(cmd, "ask")) {
            char *t = tok(&a);
            if (!t || !stas_isvar(t)) STAS_ERR("ask needs a variable a-z");
            char in[16]; readline(in, sizeof in);
            const char *p = in; int neg = 0, d = 0; long long n = 0;
            while (*p == ' ') p++;
            if (*p == '-') { neg = 1; p++; }
            while (*p >= '0' && *p <= '9') { if (n < 100000000LL) n = n * 10 + (*p - '0'); p++; d++; }
            stas_v[t[0] - 'a'] = d ? stas_clamp(neg ? -n : n) : -1;
        }
        else if (streq(cmd, "let")) {
            char *x = tok(&a), *eq = tok(&a), *t1 = tok(&a);
            if (!x || !stas_isvar(x) || !eq || !streq(eq, "=") || !t1) STAS_ERR("let: let x = A [op B]  or  let x = rnd N");
            int ok; long long r;
            if (streq(t1, "rnd")) {
                char *t2 = tok(&a); int n = t2 ? stas_val(t2, &ok) : 0;
                if (!t2 || !ok || n < 1) STAS_ERR("rnd needs a positive number");
                r = 1 + (long long)(rnd() % (u32)n);
            } else {
                int A = stas_val(t1, &ok);
                if (!ok) STAS_ERR("bad number or variable");
                r = A;
                char *op = tok(&a);
                if (op) {
                    char *t2 = tok(&a); int B = t2 ? stas_val(t2, &ok) : 0;
                    if (!t2 || !ok || op[1]) STAS_ERR("let: bad expression");
                    switch (op[0]) {
                        case '+': r = (long long)A + B; break;
                        case '-': r = (long long)A - B; break;
                        case '*': r = (long long)A * B; break;
                        case '/': if (!B) STAS_ERR("division by zero"); r = A / B; break;
                        case '%': if (!B) STAS_ERR("division by zero"); r = A % B; break;
                        default: STAS_ERR("let: operator must be + - * / %");
                    }
                }
            }
            stas_v[x[0] - 'a'] = stas_clamp(r);
        }
        else if (streq(cmd, "if")) {
            char *t1 = tok(&a), *op = tok(&a), *t2 = tok(&a), *g = tok(&a), *lab = tok(&a);
            int ok1 = 0, ok2 = 0;
            if (!t1 || !op || !t2 || !g || !lab || !streq(g, "goto")) STAS_ERR("if: if A op B goto label");
            int A = stas_val(t1, &ok1), B = stas_val(t2, &ok2), c;
            if (!ok1 || !ok2) STAS_ERR("bad number or variable");
            if (streq(op, "=") || streq(op, "==")) c = A == B;
            else if (streq(op, "!=")) c = A != B;
            else if (streq(op, "<")) c = A < B;
            else if (streq(op, ">")) c = A > B;
            else if (streq(op, "<=")) c = A <= B;
            else if (streq(op, ">=")) c = A >= B;
            else STAS_ERR("if: operator must be = != < > <= >=");
            if (c) {
                int l = stas_label(lab);
                if (l < 0) STAS_ERR("unknown label");
                pc = l;
            }
        }
        else STAS_ERR("unknown statement");
    }
}
static int stas_is_lua(int idx) {                       /* первая строка файла: --lua */
    const u8 *d = fsdata[idx]; int n = fsn[idx].size;
    return n >= 5 && d[0] == '-' && d[1] == '-' && d[2] == 'l' && d[3] == 'u' && d[4] == 'a' && (n == 5 || d[5] == '\n' || d[5] == '\r' || d[5] == ' ');
}
static void stas_run_idx(int idx) {
    if (stas_is_lua(idx)) { lua_run_src((const char *)fsdata[idx], fsn[idx].size, fsn[idx].name); return; }
    if (stas_load(idx) < 0) { puts("stas: script is too long (max 160 lines)\n"); return; }
    stas_exec();
}
static void stas_run_name(const char *name) {
    if (!stas_okname(name)) { puts("stas: bad package name\n"); return; }
    int i = stas_node(name);
    if (i < 0) { puts("stas: not installed: "); puts(name); puts("   (stas install NAME)\n"); return; }
    stas_run_idx(i);
}
/* команда, неизвестная оболочке: вдруг это установленный пакет */
static int stas_try_app(const char *cmd) {
    if (!stas_okname(cmd)) return 0;
    int i = stas_node(cmd);
    if (i < 0) return 0;
    stas_run_idx(i);
    return 1;
}

static void cmd_stas(char *args) {
    char *sub = tok(&args), *a = tok(&args);
    if (!sub) {
        puts("stas - package manager (packages come from repository or offline)\n"
             "  stas update            download the package index\n"
             "  stas list              show packages ([x] = installed)\n"
             "  stas info NAME         details of a package\n"
             "  stas install NAME      download, verify (SHA-256) and install\n"
             "  stas remove NAME       uninstall\n"
             "  stas run NAME          run (an installed package is also a command)\n"
             "  stas repo [URL|default|host|offline]  show or set the repository\n");
        return;
    }
    if (streq(sub, "update")) stas_update();
    else if (streq(sub, "list") || streq(sub, "ls")) stas_list();
    else if (streq(sub, "info")) { if (a) stas_info(a); else puts("usage: stas info NAME\n"); }
    else if (streq(sub, "install") || streq(sub, "add")) { if (a) stas_install(a); else puts("usage: stas install NAME\n"); }
    else if (streq(sub, "remove") || streq(sub, "rm")) { if (a) stas_remove(a); else puts("usage: stas remove NAME\n"); }
    else if (streq(sub, "run")) { if (a) stas_run_name(a); else puts("usage: stas run NAME\n"); }
    else if (streq(sub, "repo")) {
        if (!a) { char r[200]; stas_repo_get(r, sizeof r); puts("Repository: "); puts(r); putc('\n'); }
        else if (streq(a, "default")) {
            int i = stas_node(".repo");
            if (i >= 0) { fs_remove(i); fs_sync(); }
            puts("Repository reset to the default.\n");
        } else if (streq(a, "host") || streq(a, "local")) {
            const char *h = "http://10.0.2.2:8000";
            int r = stas_put(".repo", h, slen(h));
            if (r < 0) fs_err(r); else { puts("Repository set to host (http://10.0.2.2:8000). Now run: stas update\n"); }
        } else if (streq(a, "offline") || streq(a, "builtin")) {
            const char *off = "offline";
            int r = stas_put(".repo", off, slen(off));
            if (r < 0) fs_err(r); else { puts("Repository set to offline (built-in). Now run: stas update\n"); }
        } else if (a[0] == 'h' && a[1] == 't' && a[2] == 't' && a[3] == 'p' &&
                   ((a[4] == ':' && a[5] == '/' && a[6] == '/') || (a[4] == 's' && a[5] == ':' && a[6] == '/' && a[7] == '/')) &&
                   slen(a) < 190) {
            int r = stas_put(".repo", a, slen(a));
            if (r < 0) fs_err(r); else { puts("Repository set. Now run: stas update\n"); }
        } else puts("stas: the URL must start with http:// or https:// (or 'default', 'host', 'offline')\n");
    }
    else { puts("stas: unknown subcommand: "); puts(sub); puts("   (type 'stas' for help)\n"); }
}
#endif
