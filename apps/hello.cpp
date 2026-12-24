/* apps/hello.cpp - минимальный пример нативного C++ ELF64-приложения для CravgOS 0.11.0 */
#include "../sdk/cravg_sdk.h"

namespace {

int g_ctor_magic = 0;
struct CtorProbe { CtorProbe() { g_ctor_magic = 110; } };
CtorProbe g_probe;

struct Greeter {
    virtual ~Greeter() {}
    virtual const char *kind() const = 0;
};

struct CppGreeter : public Greeter {
    cravg::String msg;
    CppGreeter(const char *ver) : msg("Hello from Native C++ ELF64 on CravgOS ") {
        msg.append(ver ? ver : "?");
    }
    const char *kind() const override { return msg.c_str(); }
};

struct HelloWin {
    const cravg_api *api;
    cravg::String line1;
    cravg::String line2;
    int clicks;
};

void on_draw(void *st, int surf, int w, int h) {
    HelloWin *s = static_cast<HelloWin *>(st);
    const cravg_api *a = s->api;
    a->gfx_target(surf);
    a->gfx_grad(0, 0, w, h, 0x0f172a, 0x1e293b, 1);
    a->gfx_fill(0, 0, w, 28, 0x1d4ed8, 255);
    a->gfx_text(10, 6, "Native C++ Hello App (ELF64)", 28, 0xFFFFFF, 1);
    a->gfx_text(12, 44, s->line1.c_str(), (int)s->line1.size(), 0x38BDF8, 1);
    a->gfx_text(12, 68, s->line2.c_str(), (int)s->line2.size(), 0xE2E8F0, 1);
    char b[64];
    int n = snprintf(b, sizeof b, "C++ ctor=%d  clicks=%d  (click anywhere!)", g_ctor_magic, s->clicks);
    a->gfx_text(12, 98, b, n, 0x4ADE80, 1);
}

int on_mouse(void *st, int ev, int, int, int btn, int, int) {
    HelloWin *s = static_cast<HelloWin *>(st);
    if (ev == CRAVG_MEV_DOWN && btn == 1) {
        s->clicks++;
        if (s->api->audio_tone) s->api->audio_tone(520 + (cravg_u32)(s->clicks % 5) * 60, 40);
        return 1;
    }
    return 0;
}

void on_close(void *st) {
    delete static_cast<HelloWin *>(st);
}

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    CppGreeter *g = new CppGreeter(api->os_version);
    cravg::Vector<int> nums;
    for (int i = 1; i <= 5; i++) nums.push_back(i * i);
    int sum = 0;
    for (size_t i = 0; i < nums.size(); i++) sum += nums[i];

    if (mode == CRAVG_MODE_CLI) {
        char buf[160];
        snprintf(buf, sizeof buf, "%s\nC++ runtime check: ctor=%d sum(1^2..5^2)=%d args='%s'\n",
                 g->kind(), g_ctor_magic, sum, args ? args : "");
        api->puts(buf);
        cravg_u32 sz = 0;
        cravg_u8 *txt = api->iso_read_alloc("/share/v011.txt", &sz);
        if (txt) {
            snprintf(buf, sizeof buf, "ISO9660 /share/v011.txt: %u bytes loaded\n", (unsigned)sz);
            api->puts(buf);
            api->free(txt);
        }
        delete g;
        return 0;
    }

    HelloWin *st = new HelloWin();
    st->api = api;
    st->line1.assign(g->kind());
    char b[96];
    snprintf(b, sizeof b, "ABI v%u | Vector sum=%d | SSE2 ready", (unsigned)api->abi_version, sum);
    st->line2.assign(b);
    st->clicks = 0;
    delete g;

    strcpy(out->title, "Hello C++ ELF64");
    strcpy(out->class_name, "hello_elf");
    out->init_w = 420; out->init_h = 150;
    out->min_w = 280; out->min_h = 120;
    out->state = st;
    out->on_draw = on_draw;
    out->on_tick = nullptr;
    out->on_key = nullptr;
    out->on_mouse = on_mouse;
    out->on_resize = nullptr;
    out->on_close = on_close;
    return 0;
}
