/* apps/libcravgmath.c - Настоящая разделяемая библиотека Linux x86_64 ELF64 (/lib/libcravgmath.so).
 * Экспортирует функции игровой логики для динамической линковки (DT_NEEDED + R_X86_64_GLOB_DAT и dlopen/dlsym). */

__attribute__((dllexport)) int cm_paddle_clamp(int x, int w, int max_w) {
    if (x < 4) return 4;
    if (x + w > max_w - 4) return max_w - 4 - w;
    return x;
}

__attribute__((dllexport)) int cm_bounce_score(int score, int row, int combo) {
    int base = (5 - row) * 10;
    if (base < 10) base = 10;
    return score + base * (combo > 0 ? combo : 1);
}

__attribute__((dllexport)) unsigned int cm_brick_color(int row) {
    static const unsigned int pal[5] = {
        0xEF4444u, /* red */
        0xF97316u, /* orange */
        0xEAB308u, /* yellow */
        0x22C55Eu, /* green */
        0x38BDF8u  /* cyan */
    };
    if (row < 0) row = 0;
    return pal[row % 5];
}
