#!/usr/bin/env python3
"""Build the browser emulator once: fetch esp32sim (MIT, pinned), add the Flipper board, compile to WebAssembly.

Needs git, curl, rustup. Everything lands in emulator/.build (not in git).
"""
import shutil
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
BUILD = HERE / ".build"
SRC = BUILD / "esp32sim"
RUN = BUILD / "run"
COMMIT = "df873fe5de8746952d4bb556fe1c7d1fa2d6b2dc"


def git(*args, check=True, **kw):
    return subprocess.run(["git", "-C", str(SRC), *args], check=check, **kw).returncode == 0


def edit(path, old, new):
    f = SRC / path
    s = f.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"{path}: expected exactly one match for {old!r}")
    f.write_text(s.replace(old, new))


def fetch():
    if not (SRC / ".git").exists():
        subprocess.run(["git", "init", "-q", str(SRC)], check=True)
        git("remote", "add", "origin", "https://github.com/mikroverk/esp32sim")
    if not git("cat-file", "-e", COMMIT, check=False, stderr=subprocess.DEVNULL):
        git("fetch", "-q", "--depth", "1", "origin", COMMIT)
    git("checkout", "-q", "-f", COMMIT)


def patch():
    shutil.copy(HERE / "board.rs", SRC / "esp32/src/board/flipper.rs")
    shutil.copy(HERE / "wasm_api.rs", SRC / "wasm/src/flipper.rs")
    for path, old, new in EDITS:
        edit(path, old, new)


def main():
    RUN.mkdir(parents=True, exist_ok=True)
    fetch()
    patch()
    # esp32sim's own tools: pinned boot ROMs (checked by SHA-256) and the WebAssembly build
    subprocess.run(["sh", str(SRC / "tools/fetch-rom-elfs.sh"), str(BUILD / "rom")], check=True)
    subprocess.run(["sh", str(SRC / "tools/wasm-build.sh")], check=True)
    for f in (SRC / "web/wasm/esp32sim.wasm", SRC / "web/wasm/jit.mjs", BUILD / "rom/esp32_rev300_rom.elf"):
        shutil.copy(f, RUN)
    print("Fertig. Starten mit emulator/start.py")


EDITS = [
    ("esp32/src/board/mod.rs", "pub mod ulanzi;", "pub mod ulanzi;\npub mod flipper;"),
    ("esp32/src/board/mod.rs", '        "cyd" |', '        "flipper" => Some(Box::new(flipper::Flipper::new())),\n        "cyd" |'),
    ("wasm/src/lib.rs", "esp32::machine([0x24, 0x6f, 0x28, 0, 0x11, 0x22], flash_bytes)", "esp32::machine(esp32::board::flipper::mac(), flash_bytes)"),
    ("wasm/src/lib.rs", "mod network;", "mod network;\nmod flipper;"),

    # Speed: 512 LEDs are 1.5 million pulse edges per second, and every edge ended a scheduling round. Only
    # schedule what the software notices (transmit threshold, end of the frame) and keep the edges off the pin
    # model; the board gets the decoded frame anyway.
    ("esp32/src/rmt.rs", """            self.level(n, half & 0x8000 != 0);
            if duration == 0 {""", """            self.ch[n].level = half & 0x8000 != 0;
            if duration == 0 {"""),
    ("esp32/src/rmt.rs", """        self.ch
            .iter()
            .filter(|c| c.running)
            .map(|c| c.remaining.max(1))
            .min()""", """        (0..CHANNELS)
            .filter(|&n| self.ch[n].running)
            .map(|n| self.until_event(n))
            .min()"""),
    ("esp32/src/rmt.rs", "    fn advance(&mut self, n: usize, mut ticks: u64) {", """    /// Ticks until the software can notice something: the threshold interrupt or the end of the stream.
    fn until_event(&self, n: usize) -> u64 {
        let (c, div) = (&self.ch[n], self.divider(n));
        let (mut t, mut rd, mut since) = (c.remaining, c.rd, c.since_threshold);
        if c.phase == 1 {
            let low = u64::from((c.symbol >> 16) & 0x7fff);
            if low == 0 { return t.max(1); }
            t += low * div;
        }
        let limit = self.regs.read(0xd0 + n as u32 * 4) & 0x1ff;
        let words = self.words(n).max(1);
        for _ in 0..words {
            rd += 1;
            since += 1;
            if limit != 0 && since >= limit { break; }
            if rd >= words { if self.regs.read(0xf0) & 2 == 0 { break; } rd = 0; }
            let sym = self.mem[(n * WORDS + rd) % self.mem.len()];
            let (high, low) = (u64::from(sym & 0x7fff), u64::from((sym >> 16) & 0x7fff));
            t += high * div;
            if high == 0 || low == 0 { break; }
            t += low * div;
        }
        t.max(1)
    }

    fn advance(&mut self, n: usize, mut ticks: u64) {"""),
]

if __name__ == "__main__":
    main()
