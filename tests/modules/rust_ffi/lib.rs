#![no_std]

use core::panic::PanicInfo;

#[panic_handler]
fn panic(_info: &PanicInfo<'_>) -> ! {
    loop {
        core::hint::spin_loop();
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn dmk_rust_blocks_key(keycode: u32, blocked_keycode: u32) -> u32 {
    u32::from(keycode == blocked_keycode)
}
