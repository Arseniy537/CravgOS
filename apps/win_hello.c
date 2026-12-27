/* apps/win_hello.c - настоящий Windows x86_64 PE32+ (.exe) тест для мини-Wine слоя CravgOS 0.16.0 (winrun).
 * Компилируется обычным MinGW gcc с импортами из kernel32.dll (работает и в Windows, и в CravgOS!). */
#include <stdint.h>

#define WINAPI __attribute__((ms_abi))
typedef void *HANDLE;
typedef uint32_t DWORD;

__declspec(dllimport) HANDLE WINAPI GetStdHandle(DWORD nStdHandle);
__declspec(dllimport) int    WINAPI WriteFile(HANDLE hFile, const void *buf, DWORD nBytes, DWORD *nWritten, void *ov);
__declspec(dllimport) DWORD  WINAPI GetTickCount(void);
__declspec(dllimport) void   WINAPI ExitProcess(DWORD code);

static void wprint(HANDLE h, const char *s) {
    DWORD n = 0, w = 0;
    while (s[n]) n++;
    WriteFile(h, s, n, &w, 0);
}

static void wprint_u32(HANDLE h, DWORD v) {
    char buf[16];
    int i = 0;
    if (v == 0) buf[i++] = '0';
    else {
        char tmp[16]; int k = 0;
        while (v > 0) { tmp[k++] = (char)('0' + (v % 10)); v /= 10; }
        while (k > 0) buf[i++] = tmp[--k];
    }
    DWORD w = 0;
    WriteFile(h, buf, (DWORD)i, &w, 0);
}

void WINAPI win_entry(void) {
    HANDLE out = GetStdHandle((DWORD)-11);
    wprint(out, "Hello from Windows x86_64 PE32+ (.exe) on CravgOS Mini-Wine!\n");
    wprint(out, "kernel32.dll GetTickCount() = ");
    wprint_u32(out, GetTickCount());
    wprint(out, " ms\nPE32+ IAT + .reloc + ExitProcess(0) OK!\n");
    ExitProcess(0);
}
