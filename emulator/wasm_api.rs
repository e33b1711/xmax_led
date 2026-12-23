//! Extra exports for the Flipper page (emulator/index.html). Copied into esp32sim by emulator/build.py.
use super::Emu;
use esp32::board::flipper::HOST;

/// MAC of the next emulator created with the board `flipper`: high 16 and low 32 bits.
#[no_mangle]
pub extern "C" fn flipper_set_mac(hi: u32, lo: u32) {
    let (h, l) = (hi.to_be_bytes(), lo.to_be_bytes());
    HOST.lock().unwrap().mac = [h[2], h[3], l[0], l[1], l[2], l[3]];
}
/// What the sensor feels: acceleration in g and rotation in degrees/s, both in sensor axes.
#[no_mangle]
pub extern "C" fn flipper_imu(ax: f32, ay: f32, az: f32, gx: f32, gy: f32, gz: f32) {
    let mut h = HOST.lock().unwrap();
    h.accel = [ax, ay, az].map(|v| v.clamp(-1.99, 1.99));
    h.gyro = [gx, gy, gz].map(|v| v.clamp(-990.0, 990.0));
}
/// # Safety
/// `e` must point to a live emulator to which the caller has exclusive access.
#[no_mangle]
pub unsafe extern "C" fn flipper_touch(e: *mut Emu, pin: u32, touched: u32) {
    unsafe { &mut *e }.m.bus().set_touch_input(pin as u8, touched != 0);
}
/// Copies the LED colours (chain order, RGB) to `out` and returns the number of frames so far.
/// # Safety
/// `e` must point to a live emulator to which the caller has exclusive access, `out` to 1536 writable bytes.
#[no_mangle]
pub unsafe extern "C" fn flipper_leds(e: *mut Emu, out: *mut u8) -> u32 {
    let e = unsafe { &mut *e };
    let Some((leds, updates)) = e.m.bus().board().leds() else { return 0 };
    let out = unsafe { std::slice::from_raw_parts_mut(out, 1536) };
    for (o, c) in out.chunks_exact_mut(3).zip(leds) { o.copy_from_slice(c); }
    updates as u32
}
/// Copies the settings (NVS partition, 0x5000 bytes at 0x9000) to `out`; 1 = done.
/// # Safety
/// `e` must point to a live emulator to which the caller has exclusive access, `out` to 0x5000 writable bytes.
#[no_mangle]
pub unsafe extern "C" fn flipper_nvs(e: *mut Emu, out: *mut u8) -> u32 {
    let e = unsafe { &mut *e };
    let bus = e.m.bus();
    let Some(d) = bus.read_flash(0x9000, 0x5000) else { return 0 };
    unsafe { std::ptr::copy_nonoverlapping(d.as_ptr(), out, 0x5000) };
    1
}
