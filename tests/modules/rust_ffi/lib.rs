#![no_std]

use core::panic::PanicInfo;
use core::sync::atomic::{AtomicBool, Ordering};

const F24: u32 = 0x73;
const F23: u16 = 0x72;
const SENSOR_ADDRESS: u8 = 0x68;

static FORWARDED_PRESS: AtomicBool = AtomicBool::new(false);

unsafe extern "C" {
    fn hal_i2c_init(sda: u8, scl: u8, freq_hz: u32) -> bool;
    fn hal_i2c_read_reg(addr: u8, reg: u8, data: *mut u8, len: usize) -> bool;
    fn keyboard_send_key(keycode: u16, pressed: bool);
}

#[panic_handler]
fn panic(_info: &PanicInfo<'_>) -> ! {
    loop {
        core::hint::spin_loop();
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn keyboard_platform_init() {
    // These pins are unused by the Nizkoteno example.
    unsafe { hal_i2c_init(20, 21, 100_000) };
}

#[unsafe(no_mangle)]
pub extern "C" fn hook_process_key(keycode: u32, pressed: bool) -> bool {
    if keycode != F24 {
        return false;
    }

    if pressed {
        let mut sample = 0;
        let ok = unsafe { hal_i2c_read_reg(SENSOR_ADDRESS, 0, &mut sample, 1) };
        FORWARDED_PRESS.store(ok && sample == 0x42, Ordering::Relaxed);
    }

    if FORWARDED_PRESS.load(Ordering::Relaxed) {
        unsafe { keyboard_send_key(F23, pressed) };
    }
    if !pressed {
        FORWARDED_PRESS.store(false, Ordering::Relaxed);
    }
    true
}

#[unsafe(no_mangle)]
pub extern "C" fn dmk_rust_ffi_probe_anchor() {}
