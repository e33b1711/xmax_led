//! The LED hourglass ("Flipper"): classic ESP32 with 512 WS2812 on GPIO 16, a BMI160 on I2C0 at 0x68,
//! two capacitive pads (GPIO 4 and 13, handled by the touch model) and a MOSFET for the matrix supply
//! on GPIO 25. Copied into esp32sim by emulator/build.py.
use esp_periph::i2c::I2cDevice;
use esp_soc::devices::{bmi160::Bmi160, Ws2812Chain};
use esp_soc::BoardModel;
use std::sync::{Arc, Mutex};

pub const PIN_MATRIX: u8 = 16;
pub const PIN_POWER: u8 = 25;
pub const LEDS: usize = 512;

/// Set by the page: what the sensor feels (g and degrees/s in sensor axes) and the chip's MAC.
#[derive(Clone, Copy)]
pub struct Host { pub accel: [f32; 3], pub gyro: [f32; 3], pub mac: [u8; 6] }
pub static HOST: Mutex<Host> = Mutex::new(Host { accel: [0.0, -1.0, 0.0], gyro: [0.0; 3], mac: [0x24, 0x6f, 0x28, 0, 0x11, 0x22] });
pub fn mac() -> [u8; 6] { HOST.lock().unwrap().mac }

/// The BMI160 model of esp32sim with live samples in the data registers instead of its motion script.
struct LiveImu { inner: Bmi160, ptr: u8, first: bool, sample: [u8; 12], gyr_lsb: f32, acc_lsb: f32 }
impl LiveImu {
    fn new() -> Self {
        LiveImu { inner: Bmi160::new(Arc::default(), 240_000_000), ptr: 0, first: true, sample: [0; 12], gyr_lsb: 16.4, acc_lsb: 16384.0 }
    }
}
impl I2cDevice for LiveImu {
    fn start(&mut self, read: bool) -> bool {
        if read {
            let h = *HOST.lock().unwrap();   // latch one consistent sample per read burst
            for i in 0..3 {
                self.sample[2 * i..2 * i + 2].copy_from_slice(&((h.gyro[i] * self.gyr_lsb) as i16).to_le_bytes());
                self.sample[6 + 2 * i..8 + 2 * i].copy_from_slice(&((h.accel[i] * self.acc_lsb) as i16).to_le_bytes());
            }
        } else { self.first = true; }
        self.inner.start(read)
    }
    fn write(&mut self, b: u8) -> bool {
        if self.first { self.ptr = b; self.first = false; } else {
            match self.ptr {
                0x41 => self.acc_lsb = match b & 15 { 5 => 8192.0, 8 => 4096.0, 12 => 2048.0, _ => 16384.0 },
                0x43 => self.gyr_lsb = 16.4 * (1u32 << (b & 7).min(4)) as f32,
                _ => {}
            }
            self.ptr = self.ptr.wrapping_add(1);
        }
        self.inner.write(b)
    }
    fn read(&mut self) -> u8 {
        let v = self.inner.read();
        let r = self.ptr;
        self.ptr = self.ptr.wrapping_add(1);
        if (0x0c..0x18).contains(&r) { self.sample[usize::from(r - 0x0c)] } else { v }
    }
    fn stop(&mut self) { self.inner.stop() }
}

pub struct Flipper { chain: Ws2812Chain, powered: bool }
impl Default for Flipper { fn default() -> Self { Self::new() } }
impl Flipper { pub fn new() -> Self { Flipper { chain: Ws2812Chain::new(LEDS), powered: false } } }
impl BoardModel for Flipper {
    fn name(&self) -> &'static str { "flipper" }
    fn gpio_changes(&mut self, changes: &[(u8, bool)]) {
        for &(pin, level) in changes { if pin == PIN_POWER && level != self.powered {
            self.powered = level;
            if !level { self.chain.leds.fill([0; 3]); self.chain.updates += 1; }
        } }
    }
    fn rmt_frame(&mut self, pin: u8, bits: &[bool]) { if pin == PIN_MATRIX && self.powered { self.chain.from_bits(bits); } }
    fn i2c_devices(&mut self) -> Vec<(u8, u8, Box<dyn I2cDevice>)> { vec![(0, 0x68, Box::new(LiveImu::new()))] }
    /// In chain order; the page knows how the chain runs through the case.
    fn leds(&self) -> Option<(&[[u8; 3]], u64)> { Some((&self.chain.leds, self.chain.updates)) }
    fn report(&self) -> String {
        let lit = self.chain.leds.iter().filter(|c| c.iter().any(|&v| v != 0)).count();
        format!("[emu] flipper: {} matrix frames, {lit} of {LEDS} LEDs lit, power {}", self.chain.updates, self.powered)
    }
}
