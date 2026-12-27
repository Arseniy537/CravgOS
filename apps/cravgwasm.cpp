/* apps/cravgwasm.cpp - Безопасная песочница WebAssembly 1.0 MVP (CravgWASM) для CravgOS 0.15.0 (ABI v2).
 * Позволяет запускать .wasm приложения (написанные на Rust/Zig/C/AssemblyScript) в изолированной
 * линейной памяти 64 КБ с лимитом инструкций на кадр (невозможно уронить или повесить ядро). */
#include "cravg_sdk.h"
#include "cravg_ui.h"

namespace {

constexpr int WASM_MAX_TYPES   = 32;
constexpr int WASM_MAX_FUNCS   = 64;
constexpr int WASM_MAX_EXPORTS = 32;
constexpr int WASM_MAX_GLOBALS = 32;
constexpr int WASM_MEM_SIZE    = 65536;
constexpr int WASM_STACK_MAX   = 512;
constexpr int WASM_FRAMES_MAX  = 32;
constexpr int WASM_CTRL_MAX    = 64;
constexpr int WASM_OPS_BUDGET  = 150000;

struct WasmType {
    int nparams, nresults;
};

struct WasmFunc {
    int type_idx;
    int is_import;
    int host_id; /* 1=fill_rect, 2=draw_text, 3=time_ms, 4=key_down, 5=print */
    const cravg_u8 *code;
    cravg_u32 code_len;
    int nlocals;
};

struct WasmExport {
    char name[32];
    int kind;
    int idx;
};

struct WasmVm {
    const struct cravg_api *api;
    cravg_u8 *raw;
    cravg_u32 raw_len;
    WasmType types[WASM_MAX_TYPES];
    int ntypes;
    WasmFunc funcs[WASM_MAX_FUNCS];
    int nfuncs;
    int nimports;
    WasmExport exports[WASM_MAX_EXPORTS];
    int nexports;
    int globals[WASM_MAX_GLOBALS];
    int nglobals;
    cravg_u8 *mem; /* 64 КБ изолированная линейная память */
    int vstack[WASM_STACK_MAX];
    int sp;
    int ops_used;
    int trapped;
    char trap_msg[80];
    char last_out[128];
    int surf_w, surf_h;
};

static int scmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static void scpy(char *d, int cap, const char *s) {
    int i = 0; if (s) while (s[i] && i < cap - 1) { d[i] = s[i]; i++; } d[i] = 0;
}

static cravg_u32 rd_uleb(const cravg_u8 *b, cravg_u32 len, cravg_u32 &p) {
    cravg_u32 res = 0, sh = 0;
    while (p < len && sh < 35) {
        cravg_u8 c = b[p++];
        res |= (cravg_u32)(c & 0x7F) << sh;
        if (!(c & 0x80)) break;
        sh += 7;
    }
    return res;
}

static int rd_sleb(const cravg_u8 *b, cravg_u32 len, cravg_u32 &p) {
    cravg_u32 res = 0, sh = 0;
    cravg_u8 c = 0;
    while (p < len && sh < 35) {
        c = b[p++];
        res |= (cravg_u32)(c & 0x7F) << sh;
        sh += 7;
        if (!(c & 0x80)) break;
    }
    if (sh < 32 && (c & 0x40)) res |= (~0u << sh);
    return (int)res;
}

static void vm_trap(WasmVm *vm, const char *msg) {
    vm->trapped = 1;
    scpy(vm->trap_msg, sizeof vm->trap_msg, msg);
}

static int wasm_load(WasmVm *vm, cravg_u8 *data, cravg_u32 len) {
    vm->raw = data; vm->raw_len = len;
    vm->ntypes = vm->nfuncs = vm->nimports = vm->nexports = vm->nglobals = 0;
    vm->trapped = 0; vm->trap_msg[0] = 0;
    if (!data || len < 8 || data[0] != 0x00 || data[1] != 'a' || data[2] != 's' || data[3] != 'm') {
        vm_trap(vm, "not a valid .wasm binary");
        return -1;
    }
    for (int i = 0; i < WASM_MEM_SIZE; i++) vm->mem[i] = 0;
    cravg_u32 p = 8;
    int code_idx = 0;
    while (p < len) {
        cravg_u8 sec = data[p++];
        cravg_u32 slen = rd_uleb(data, len, p);
        if (p + slen > len) { vm_trap(vm, "truncated wasm section"); return -2; }
        cravg_u32 sp = p, send = p + slen;
        if (sec == 1) { /* Type */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            for (cravg_u32 i = 0; i < cnt && vm->ntypes < WASM_MAX_TYPES; i++) {
                if (sp < send && data[sp] == 0x60) sp++;
                cravg_u32 np = rd_uleb(data, send, sp); sp += np;
                cravg_u32 nr = rd_uleb(data, send, sp); sp += nr;
                vm->types[vm->ntypes++] = {(int)np, (int)nr};
            }
        } else if (sec == 2) { /* Import */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            for (cravg_u32 i = 0; i < cnt && vm->nfuncs < WASM_MAX_FUNCS; i++) {
                cravg_u32 ml = rd_uleb(data, send, sp); sp += ml;
                cravg_u32 nl = rd_uleb(data, send, sp);
                char nm[32]; int k = 0;
                for (cravg_u32 j = 0; j < nl && sp < send; j++, sp++) if (k < 31) nm[k++] = (char)data[sp];
                nm[k] = 0;
                cravg_u8 kind = (sp < send) ? data[sp++] : 0;
                if (kind == 0) {
                    cravg_u32 ti = rd_uleb(data, send, sp);
                    WasmFunc &f = vm->funcs[vm->nfuncs++];
                    f = {(int)ti, 1, 0, nullptr, 0, 0};
                    if (scmp(nm, "fill_rect") == 0) f.host_id = 1;
                    else if (scmp(nm, "draw_text") == 0) f.host_id = 2;
                    else if (scmp(nm, "time_ms") == 0) f.host_id = 3;
                    else if (scmp(nm, "key_down") == 0) f.host_id = 4;
                    else if (scmp(nm, "print") == 0) f.host_id = 5;
                    vm->nimports++;
                } else if (kind == 2) {
                    cravg_u8 fl = data[sp++]; (void)rd_uleb(data, send, sp); if (fl & 1) (void)rd_uleb(data, send, sp);
                }
            }
            code_idx = vm->nfuncs;
        } else if (sec == 3) { /* Function */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            code_idx = vm->nfuncs;
            for (cravg_u32 i = 0; i < cnt && vm->nfuncs < WASM_MAX_FUNCS; i++) {
                cravg_u32 ti = rd_uleb(data, send, sp);
                vm->funcs[vm->nfuncs++] = {(int)ti, 0, 0, nullptr, 0, 0};
            }
        } else if (sec == 6) { /* Global */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            for (cravg_u32 i = 0; i < cnt && vm->nglobals < WASM_MAX_GLOBALS; i++) {
                sp += 2; /* type + mut */
                int val = 0;
                if (sp < send && data[sp] == 0x41) { sp++; val = rd_sleb(data, send, sp); }
                while (sp < send && data[sp] != 0x0B) sp++;
                if (sp < send) sp++;
                vm->globals[vm->nglobals++] = val;
            }
        } else if (sec == 7) { /* Export */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            for (cravg_u32 i = 0; i < cnt && vm->nexports < WASM_MAX_EXPORTS; i++) {
                cravg_u32 nl = rd_uleb(data, send, sp);
                WasmExport &ex = vm->exports[vm->nexports];
                int k = 0;
                for (cravg_u32 j = 0; j < nl && sp < send; j++, sp++) if (k < 31) ex.name[k++] = (char)data[sp];
                ex.name[k] = 0;
                ex.kind = (sp < send) ? data[sp++] : 0;
                ex.idx  = (int)rd_uleb(data, send, sp);
                vm->nexports++;
            }
        } else if (sec == 10) { /* Code */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            for (cravg_u32 i = 0; i < cnt && (code_idx + (int)i) < vm->nfuncs; i++) {
                cravg_u32 bsz = rd_uleb(data, send, sp);
                cravg_u32 bend = sp + bsz;
                cravg_u32 lcnt = rd_uleb(data, bend, sp);
                int nloc = 0;
                for (cravg_u32 j = 0; j < lcnt; j++) {
                    nloc += (int)rd_uleb(data, bend, sp);
                    if (sp < bend) sp++; /* valtype */
                }
                WasmFunc &f = vm->funcs[code_idx + (int)i];
                f.code = data + sp;
                f.code_len = bend > sp ? (bend - sp) : 0;
                f.nlocals = nloc;
                sp = bend;
            }
        } else if (sec == 11) { /* Data */
            cravg_u32 cnt = rd_uleb(data, send, sp);
            for (cravg_u32 i = 0; i < cnt && sp < send; i++) {
                (void)rd_uleb(data, send, sp); /* flags/memidx */
                int off = 0;
                if (sp < send && data[sp] == 0x41) { sp++; off = rd_sleb(data, send, sp); }
                while (sp < send && data[sp] != 0x0B) sp++;
                if (sp < send) sp++;
                cravg_u32 dlen = rd_uleb(data, send, sp);
                for (cravg_u32 j = 0; j < dlen && sp < send; j++, sp++) {
                    if (off + (int)j >= 0 && off + (int)j < WASM_MEM_SIZE) vm->mem[off + (int)j] = data[sp];
                }
            }
        }
        p = send;
    }
    return 0;
}

static int wasm_find_export(WasmVm *vm, const char *name) {
    for (int i = 0; i < vm->nexports; i++)
        if (vm->exports[i].kind == 0 && scmp(vm->exports[i].name, name) == 0) return vm->exports[i].idx;
    return -1;
}

/* Поиск matching end / else для структурного управления потоком */
static cravg_u32 wasm_skip_block(const cravg_u8 *c, cravg_u32 len, cravg_u32 p, int stop_on_else) {
    int depth = 1;
    while (p < len && depth > 0) {
        cravg_u8 op = c[p++];
        if (op == 0x02 || op == 0x03 || op == 0x04) { depth++; if (p < len) p++; }
        else if (op == 0x05) { if (depth == 1 && stop_on_else) return p; }
        else if (op == 0x0B) { depth--; if (depth == 0) return p; }
        else if (op == 0x0C || op == 0x0D || op == 0x10 || op == 0x20 || op == 0x21 || op == 0x22 || op == 0x23 || op == 0x24) {
            (void)rd_uleb(c, len, p);
        } else if (op == 0x41) { (void)rd_sleb(c, len, p); }
        else if (op >= 0x28 && op <= 0x3E) { (void)rd_uleb(c, len, p); (void)rd_uleb(c, len, p); }
    }
    return len;
}

static int wasm_exec_func(WasmVm *vm, int fidx, const int *args, int nargs, int depth) {
    if (vm->trapped || depth > 16 || fidx < 0 || fidx >= vm->nfuncs) { vm_trap(vm, "bad call"); return 0; }
    WasmFunc &f = vm->funcs[fidx];
    if (f.is_import) {
        if (f.host_id == 1 && nargs >= 5) { /* fill_rect(x,y,w,h,rgb) */
            vm->api->gfx_fill(args[0], args[1], args[2], args[3], (cravg_u32)args[4], 255);
            return 0;
        }
        if (f.host_id == 2 && nargs >= 5) { /* draw_text(x,y,ptr,len,rgb) */
            int ptr = args[2], ln = args[3];
            if (ptr >= 0 && ln > 0 && ptr + ln <= WASM_MEM_SIZE)
                vm->api->gfx_text(args[0], args[1], (const char *)(vm->mem + ptr), ln, (cravg_u32)args[4], 1);
            return 0;
        }
        if (f.host_id == 3) { return (int)vm->api->now_ms(); }
        if (f.host_id == 4 && nargs >= 1) { return vm->api->key_down ? vm->api->key_down(args[0]) : 0; }
        if (f.host_id == 5 && nargs >= 2) {
            int ptr = args[0], ln = args[1];
            if (ptr >= 0 && ln > 0 && ptr + ln <= WASM_MEM_SIZE) {
                int k = ln < 127 ? ln : 127;
                for (int i = 0; i < k; i++) vm->last_out[i] = (char)vm->mem[ptr + i];
                vm->last_out[k] = 0;
                vm->api->puts(vm->last_out);
                vm->api->putc('\n');
            }
            return 0;
        }
        return 0;
    }

    int nparams = (f.type_idx >= 0 && f.type_idx < vm->ntypes) ? vm->types[f.type_idx].nparams : 0;
    int nres    = (f.type_idx >= 0 && f.type_idx < vm->ntypes) ? vm->types[f.type_idx].nresults : 0;
    int locals[48];
    for (int i = 0; i < 48; i++) locals[i] = 0;
    for (int i = 0; i < nargs && i < 48; i++) locals[i] = args[i];
    (void)nparams;

    struct Ctrl { int kind; cravg_u32 start_p; cravg_u32 end_p; };
    Ctrl ctrl[WASM_CTRL_MAX];
    int csp = 0;
    const cravg_u8 *c = f.code;
    cravg_u32 len = f.code_len, p = 0;

    auto push = [&](int v) { if (vm->sp < WASM_STACK_MAX) vm->vstack[vm->sp++] = v; else vm_trap(vm, "stack overflow"); };
    auto pop  = [&]() -> int { if (vm->sp > 0) return vm->vstack[--vm->sp]; vm_trap(vm, "stack underflow"); return 0; };

    while (p < len && !vm->trapped) {
        if (++vm->ops_used > WASM_OPS_BUDGET) { vm_trap(vm, "sandbox op budget exceeded"); break; }
        cravg_u8 op = c[p++];
        switch (op) {
            case 0x00: vm_trap(vm, "wasm unreachable"); break;
            case 0x01: break; /* nop */
            case 0x02: case 0x03: { /* block / loop */
                if (p < len) p++; /* blocktype */
                cravg_u32 ep = wasm_skip_block(c, len, p, 0);
                if (csp < WASM_CTRL_MAX) ctrl[csp++] = {op == 0x03 ? 1 : 0, p, ep};
                break;
            }
            case 0x04: { /* if */
                if (p < len) p++;
                int cond = pop();
                cravg_u32 ep = wasm_skip_block(c, len, p, 0);
                if (cond) {
                    if (csp < WASM_CTRL_MAX) ctrl[csp++] = {0, p, ep};
                } else {
                    cravg_u32 else_p = wasm_skip_block(c, len, p, 1);
                    if (else_p < ep) {
                        if (csp < WASM_CTRL_MAX) ctrl[csp++] = {0, else_p, ep};
                        p = else_p;
                    } else {
                        p = ep;
                    }
                }
                break;
            }
            case 0x05: /* else */
                if (csp > 0) { p = ctrl[--csp].end_p; }
                break;
            case 0x0B: /* end */
                if (csp > 0) csp--;
                else p = len;
                break;
            case 0x0C: case 0x0D: { /* br / br_if */
                cravg_u32 lv = rd_uleb(c, len, p);
                int take = (op == 0x0C) ? 1 : (pop() != 0);
                if (take) {
                    if ((int)lv >= csp) { p = len; }
                    else {
                        int idx = csp - 1 - (int)lv;
                        if (ctrl[idx].kind == 1) { p = ctrl[idx].start_p; csp = idx + 1; }
                        else { p = ctrl[idx].end_p; csp = idx; }
                    }
                }
                break;
            }
            case 0x0F: p = len; break; /* return */
            case 0x10: { /* call */
                cravg_u32 ci = rd_uleb(c, len, p);
                if ((int)ci >= vm->nfuncs) { vm_trap(vm, "bad call idx"); break; }
                int ti = vm->funcs[ci].type_idx;
                int np = (ti >= 0 && ti < vm->ntypes) ? vm->types[ti].nparams : 0;
                int nr = (ti >= 0 && ti < vm->ntypes) ? vm->types[ti].nresults : 0;
                int cargs[16];
                for (int i = np - 1; i >= 0; i--) cargs[i] = pop();
                int r = wasm_exec_func(vm, (int)ci, cargs, np, depth + 1);
                if (nr > 0 && !vm->trapped) push(r);
                break;
            }
            case 0x1A: (void)pop(); break; /* drop */
            case 0x1B: { int cond = pop(), b = pop(), a = pop(); push(cond ? a : b); break; }
            case 0x20: { cravg_u32 li = rd_uleb(c, len, p); push(li < 48 ? locals[li] : 0); break; }
            case 0x21: { cravg_u32 li = rd_uleb(c, len, p); int v = pop(); if (li < 48) locals[li] = v; break; }
            case 0x22: { cravg_u32 li = rd_uleb(c, len, p); int v = vm->sp > 0 ? vm->vstack[vm->sp - 1] : 0; if (li < 48) locals[li] = v; break; }
            case 0x23: { cravg_u32 gi = rd_uleb(c, len, p); push((int)gi < vm->nglobals ? vm->globals[gi] : 0); break; }
            case 0x24: { cravg_u32 gi = rd_uleb(c, len, p); int v = pop(); if ((int)gi < vm->nglobals) vm->globals[gi] = v; break; }
            case 0x28: { /* i32.load */
                (void)rd_uleb(c, len, p); cravg_u32 off = rd_uleb(c, len, p);
                cravg_u32 addr = (cravg_u32)pop() + off;
                if (addr + 4u > WASM_MEM_SIZE) { vm_trap(vm, "mem read OOB"); break; }
                cravg_u32 v = (cravg_u32)vm->mem[addr] | ((cravg_u32)vm->mem[addr+1]<<8) |
                              ((cravg_u32)vm->mem[addr+2]<<16) | ((cravg_u32)vm->mem[addr+3]<<24);
                push((int)v);
                break;
            }
            case 0x2D: { /* i32.load8_u */
                (void)rd_uleb(c, len, p); cravg_u32 off = rd_uleb(c, len, p);
                cravg_u32 addr = (cravg_u32)pop() + off;
                if (addr >= WASM_MEM_SIZE) { vm_trap(vm, "mem read8 OOB"); break; }
                push((int)vm->mem[addr]);
                break;
            }
            case 0x36: { /* i32.store */
                (void)rd_uleb(c, len, p); cravg_u32 off = rd_uleb(c, len, p);
                cravg_u32 v = (cravg_u32)pop(), addr = (cravg_u32)pop() + off;
                if (addr + 4u > WASM_MEM_SIZE) { vm_trap(vm, "mem write OOB"); break; }
                vm->mem[addr]=(cravg_u8)v; vm->mem[addr+1]=(cravg_u8)(v>>8);
                vm->mem[addr+2]=(cravg_u8)(v>>16); vm->mem[addr+3]=(cravg_u8)(v>>24);
                break;
            }
            case 0x3A: { /* i32.store8 */
                (void)rd_uleb(c, len, p); cravg_u32 off = rd_uleb(c, len, p);
                int v = pop(); cravg_u32 addr = (cravg_u32)pop() + off;
                if (addr >= WASM_MEM_SIZE) { vm_trap(vm, "mem write8 OOB"); break; }
                vm->mem[addr] = (cravg_u8)(v & 0xFF);
                break;
            }
            case 0x41: push(rd_sleb(c, len, p)); break;
            case 0x45: push(pop() == 0 ? 1 : 0); break;
            case 0x46: { int b = pop(), a = pop(); push(a == b); break; }
            case 0x47: { int b = pop(), a = pop(); push(a != b); break; }
            case 0x48: { int b = pop(), a = pop(); push(a < b); break; }
            case 0x49: { cravg_u32 b = (cravg_u32)pop(), a = (cravg_u32)pop(); push(a < b); break; }
            case 0x4A: { int b = pop(), a = pop(); push(a > b); break; }
            case 0x4B: { cravg_u32 b = (cravg_u32)pop(), a = (cravg_u32)pop(); push(a > b); break; }
            case 0x4C: { int b = pop(), a = pop(); push(a <= b); break; }
            case 0x4D: { cravg_u32 b = (cravg_u32)pop(), a = (cravg_u32)pop(); push(a <= b); break; }
            case 0x4E: { int b = pop(), a = pop(); push(a >= b); break; }
            case 0x4F: { cravg_u32 b = (cravg_u32)pop(), a = (cravg_u32)pop(); push(a >= b); break; }
            case 0x6A: { int b = pop(), a = pop(); push(a + b); break; }
            case 0x6B: { int b = pop(), a = pop(); push(a - b); break; }
            case 0x6C: { int b = pop(), a = pop(); push(a * b); break; }
            case 0x6D: { int b = pop(), a = pop(); if (!b) vm_trap(vm, "div by zero"); else push(a / b); break; }
            case 0x6E: { cravg_u32 b = (cravg_u32)pop(), a = (cravg_u32)pop(); if (!b) vm_trap(vm, "div_u by zero"); else push((int)(a / b)); break; }
            case 0x6F: { int b = pop(), a = pop(); if (!b) vm_trap(vm, "rem by zero"); else push(a % b); break; }
            case 0x70: { cravg_u32 b = (cravg_u32)pop(), a = (cravg_u32)pop(); if (!b) vm_trap(vm, "rem_u by zero"); else push((int)(a % b)); break; }
            case 0x71: { int b = pop(), a = pop(); push(a & b); break; }
            case 0x72: { int b = pop(), a = pop(); push(a | b); break; }
            case 0x73: { int b = pop(), a = pop(); push(a ^ b); break; }
            case 0x74: { int b = pop(), a = pop(); push(a << (b & 31)); break; }
            case 0x75: { int b = pop(), a = pop(); push(a >> (b & 31)); break; }
            case 0x76: { int b = pop(); cravg_u32 a = (cravg_u32)pop(); push((int)(a >> (b & 31))); break; }
            default: vm_trap(vm, "unsupported wasm opcode"); break;
        }
    }
    return (nres > 0 && !vm->trapped && vm->sp > 0) ? pop() : 0;
}

struct WasmApp {
    const struct cravg_api *api;
    WasmVm vm;
    int fn_frame;
    int fn_main;
    int main_rc;
    char path[96];
};

static int on_tick(void *st, cravg_u32 dt_ms) {
    WasmApp *a = (WasmApp *)st;
    (void)dt_ms;
    return (a->fn_frame >= 0 && !a->vm.trapped) ? 1 : 0;
}

static void on_draw(void *st, int surf, int w, int h) {
    WasmApp *a = (WasmApp *)st;
    const struct cravg_api *api = a->api;
    int ru = (api->locale_get && api->locale_get()[0] == 'r');
    api->gfx_target(surf);
    api->gfx_fill(0, 0, w, h, UI_COL_BG, 255);

    a->vm.surf_w = w; a->vm.surf_h = h - 24;
    if (a->fn_frame >= 0 && !a->vm.trapped) {
        a->vm.ops_used = 0; a->vm.sp = 0;
        int args[2] = {w, h - 24};
        api->gfx_clip(0, 0, w, h - 24);
        wasm_exec_func(&a->vm, a->fn_frame, args, 2, 0);
        api->gfx_clip(0, 0, w, h);
    } else if (a->vm.trapped) {
        const char *hdr = ru ? "WASM Trap (песочница защитила ОС):" : "WASM Trap (sandbox protected OS):";
        api->gfx_text(16, 20, hdr, ui_slen(hdr), UI_COL_RED, 1);
        api->gfx_text(16, 44, a->vm.trap_msg, ui_slen(a->vm.trap_msg), UI_COL_TEXT, 1);
    } else {
        const char *hdr = ru ? "Модуль WASM выполнен (CLI-выход):" : "WASM module executed:";
        api->gfx_text(16, 20, hdr, ui_slen(hdr), UI_COL_GOLD, 1);
        if (a->vm.last_out[0]) api->gfx_text(16, 46, a->vm.last_out, ui_slen(a->vm.last_out), UI_COL_TEXT, 1);
    }

    api->gfx_fill(0, h - 24, w, 24, UI_COL_BAR, 255);
    api->gfx_fill(0, h - 24, w, 1, UI_COL_BORDER, 255);
    char foot[128];
    scpy(foot, sizeof foot, "WASM Sandbox (64K mem) | ");
    int k = ui_slen(foot);
    scpy(foot + k, (int)sizeof foot - k, a->path);
    ui_text_fit(api, 8, h - 20, w - 16, foot, UI_COL_DIM, 1);
}

static void on_close(void *st) {
    WasmApp *a = (WasmApp *)st;
    if (a->vm.raw) a->api->free(a->vm.raw);
    if (a->vm.mem) a->api->free(a->vm.mem);
    a->api->free(a);
}

static cravg_u8 *load_wasm_file(const struct cravg_api *api, const char *path, cravg_u32 *sz) {
    cravg_u8 *b = api->fs_read_alloc ? api->fs_read_alloc(path, sz) : nullptr;
    if (!b && api->iso_read_alloc) b = api->iso_read_alloc(path, sz);
    return b;
}

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    const char *path = (args && args[0]) ? args : "/share/demo.wasm";
    cravg_u32 sz = 0;
    cravg_u8 *buf = load_wasm_file(api, path, &sz);
    if (!buf || sz < 8) {
        if (buf) api->free(buf);
        api->puts("cravgwasm: cannot load "); api->puts(path); api->putc('\n');
        return -1;
    }

    WasmApp *a = (WasmApp *)api->calloc(1, sizeof(WasmApp));
    if (!a) { api->free(buf); return -1; }
    a->api = api;
    a->vm.api = api;
    a->vm.mem = (cravg_u8 *)api->calloc(1, WASM_MEM_SIZE);
    if (!a->vm.mem) { api->free(buf); api->free(a); return -1; }
    scpy(a->path, sizeof a->path, path);

    wasm_load(&a->vm, buf, sz);
    a->fn_frame = wasm_find_export(&a->vm, "on_frame");
    a->fn_main  = wasm_find_export(&a->vm, "main");

    if (mode == CRAVG_MODE_CLI) {
        int rc = 0;
        if (!a->vm.trapped && a->fn_main >= 0) {
            a->vm.ops_used = 0; a->vm.sp = 0;
            rc = wasm_exec_func(&a->vm, a->fn_main, nullptr, 0, 0);
        } else if (a->vm.trapped) {
            api->puts("WASM trap: "); api->puts(a->vm.trap_msg); api->putc('\n');
            rc = -2;
        }
        on_close(a);
        return rc;
    }

    if (!a->vm.trapped && a->fn_frame < 0 && a->fn_main >= 0) {
        a->vm.ops_used = 0; a->vm.sp = 0;
        a->main_rc = wasm_exec_func(&a->vm, a->fn_main, nullptr, 0, 0);
    }

    int ru = (api->locale_get && api->locale_get()[0] == 'r');
    scpy(out->title, sizeof out->title, ru ? "CravgWASM - Песочница WebAssembly" : "CravgWASM - WebAssembly Sandbox");
    scpy(out->class_name, sizeof out->class_name, "cravgwasm");
    out->init_w = 480; out->init_h = 300;
    out->min_w = 320;  out->min_h = 200;
    out->state = a;
    out->on_draw = on_draw;
    out->on_tick = on_tick;
    out->on_close = on_close;
    return 0;
}
