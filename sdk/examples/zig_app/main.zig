// sdk/examples/zig_app/main.zig - шаблон Zig GUI-приложения под CravgOS ABI v2
const CravgAppDesc = extern struct {
    title: [64]u8,
    class_name: [32]u8,
    init_w: i32,
    init_h: i32,
    min_w: i32,
    min_h: i32,
    state: ?*anyopaque,
    on_draw: ?*const fn (?*anyopaque, i32, i32, i32) callconv(.C) void,
    on_tick: ?*const fn (?*anyopaque, u32) callconv(.C) i32,
    on_key: ?*const fn (?*anyopaque, i32, i32, i32) callconv(.C) i32,
    on_mouse: ?*const fn (?*anyopaque, i32, i32, i32, i32, i32, i32) callconv(.C) i32,
    on_resize: ?*const fn (?*anyopaque, i32, i32) callconv(.C) void,
    on_close: ?*const fn (?*anyopaque) callconv(.C) void,
};

const CravgApi = extern struct {
    abi_version: u32,
    struct_size: u32,
    os_version: [*:0]const u8,
    malloc: *const fn (u64) callconv(.C) ?*anyopaque,
    calloc: *const fn (u64, u64) callconv(.C) ?*anyopaque,
    realloc: *const fn (?*anyopaque, u64) callconv(.C) ?*anyopaque,
    free: *const fn (?*anyopaque) callconv(.C) void,
    heap_stats: *const anyopaque,
    puts: *const fn ([*:0]const u8) callconv(.C) void,
    putc: *const fn (u8) callconv(.C) void,
    serial_puts: *const fn ([*:0]const u8) callconv(.C) void,
    now_ms: *const fn () callconv(.C) u32,
    delay_ms: *const fn (u32) callconv(.C) void,
    rtc_get: *const anyopaque,
    fs_ptrs: [8]*const anyopaque,
    gfx_surface: *const fn (i32, i32) callconv(.C) i32,
    gfx_free: *const fn (i32) callconv(.C) void,
    gfx_target: *const fn (i32) callconv(.C) void,
    gfx_clip: *const fn (i32, i32, i32, i32) callconv(.C) void,
    gfx_fill: *const fn (i32, i32, i32, i32, u32, u32) callconv(.C) void,
    gfx_raw: *const fn (i32, i32, i32, i32, u32) callconv(.C) void,
    gfx_px: *const fn (i32, i32) callconv(.C) u32,
    gfx_text: *const fn (i32, i32, [*]const u8, i32, u32, i32) callconv(.C) i32,
};

fn onDraw(st: ?*anyopaque, surf: i32, w: i32, h: i32) callconv(.C) void {
    const api: *const CravgApi = @ptrCast(@alignCast(st.?));
    api.gfx_target(surf);
    api.gfx_fill(0, 0, w, h, 0x161925, 255);
    const msg = "Hello from Zig on CravgOS!";
    _ = api.gfx_text(16, 20, msg.ptr, @intCast(msg.len), 0xF7A41D, 1);
}

export fn cravg_main(api: *const CravgApi, mode: i32, _: [*:0]const u8, out: *CravgAppDesc) callconv(.C) i32 {
    if (mode == 0) {
        api.puts("Hello from Zig on CravgOS!\n");
        return 0;
    }
    const title = "Zig App";
    for (title, 0..) |ch, i| out.title[i] = ch;
    out.title[title.len] = 0;
    out.init_w = 340;
    out.init_h = 120;
    out.min_w = 220;
    out.min_h = 80;
    out.state = @constCast(api);
    out.on_draw = onDraw;
    return 0;
}
