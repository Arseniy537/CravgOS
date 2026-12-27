//! sdk/examples/rust_app/src/lib.rs - шаблон Rust (no_std) GUI-приложения под CravgOS ABI v2
#![no_std]

use core::ffi::c_void;
use core::panic::PanicInfo;

#[panic_handler]
fn panic(_: &PanicInfo) -> ! { loop {} }

#[repr(C)]
pub struct CravgAppDesc {
    pub title: [u8; 64],
    pub class_name: [u8; 32],
    pub init_w: i32,
    pub init_h: i32,
    pub min_w: i32,
    pub min_h: i32,
    pub state: *mut c_void,
    pub on_draw: Option<extern "C" fn(*mut c_void, i32, i32, i32)>,
    pub on_tick: Option<extern "C" fn(*mut c_void, u32) -> i32>,
    pub on_key: Option<extern "C" fn(*mut c_void, i32, i32, i32) -> i32>,
    pub on_mouse: Option<extern "C" fn(*mut c_void, i32, i32, i32, i32, i32, i32) -> i32>,
    pub on_resize: Option<extern "C" fn(*mut c_void, i32, i32)>,
    pub on_close: Option<extern "C" fn(*mut c_void)>,
}

#[repr(C)]
pub struct CravgApi {
    pub abi_version: u32,
    pub struct_size: u32,
    pub os_version: *const u8,
    pub malloc: extern "C" fn(u64) -> *mut c_void,
    pub calloc: extern "C" fn(u64, u64) -> *mut c_void,
    pub realloc: extern "C" fn(*mut c_void, u64) -> *mut c_void,
    pub free: extern "C" fn(*mut c_void),
    pub heap_stats: extern "C" fn(*mut u64, *mut u64, *mut u64, *mut u32),
    pub puts: extern "C" fn(*const u8),
    pub putc: extern "C" fn(u8),
    pub serial_puts: extern "C" fn(*const u8),
    pub now_ms: extern "C" fn() -> u32,
    pub delay_ms: extern "C" fn(u32),
    pub rtc_get: extern "C" fn(*mut i32, *mut i32, *mut i32, *mut i32, *mut i32, *mut i32),
    pub fs_read: *const c_void,
    pub fs_write: *const c_void,
    pub fs_exists: *const c_void,
    pub fs_isdir: *const c_void,
    pub fs_mkdir: *const c_void,
    pub fs_remove: *const c_void,
    pub iso_stat: *const c_void,
    pub iso_read_alloc: *const c_void,
    pub gfx_surface: extern "C" fn(i32, i32) -> i32,
    pub gfx_free: extern "C" fn(i32),
    pub gfx_target: extern "C" fn(i32),
    pub gfx_clip: extern "C" fn(i32, i32, i32, i32),
    pub gfx_fill: extern "C" fn(i32, i32, i32, i32, u32, u32),
    pub gfx_raw: extern "C" fn(i32, i32, i32, i32, u32),
    pub gfx_px: extern "C" fn(i32, i32) -> u32,
    pub gfx_text: extern "C" fn(i32, i32, *const u8, i32, u32, i32) -> i32,
}

extern "C" fn on_draw(st: *mut c_void, surf: i32, w: i32, h: i32) {
    unsafe {
        let api = &*(st as *const CravgApi);
        (api.gfx_target)(surf);
        (api.gfx_fill)(0, 0, w, h, 0x161925, 255);
        let msg = b"Hello from Rust (no_std) on CravgOS!";
        (api.gfx_text)(16, 20, msg.as_ptr(), msg.len() as i32, 0xF7A41D, 1);
    }
}

#[no_mangle]
pub extern "C" fn cravg_main(api: *const CravgApi, mode: i32, _args: *const u8, out: *mut CravgAppDesc) -> i32 {
    unsafe {
        if mode == 0 {
            ((*api).puts)(b"Hello from Rust on CravgOS!\n\0".as_ptr());
            return 0;
        }
        let d = &mut *out;
        let t = b"Rust App\0";
        d.title[..t.len()].copy_from_slice(t);
        d.init_w = 360;
        d.init_h = 120;
        d.min_w = 240;
        d.min_h = 80;
        d.state = api as *mut c_void;
        d.on_draw = Some(on_draw);
        0
    }
}
