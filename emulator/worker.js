// Runs the emulated ESP32 in a Web Worker, paced to wall time.
// in:  {op:'boot', files:{rom,bootloader,ptable,app}, mac, nvs, cpi} | {op:'imu', v:[ax,ay,az,gx,gy,gz]} |
//      {op:'touch', pin, on} | {op:'key', data} | {op:'off'} | {op:'pause', on}
// out: {leds, frames} | {serial} | {log} | {speed, mips} | {booted} | {stopped} | {nvs}: the settings partition changed
import { createJitHost } from './.build/run/jit.mjs';
const HZ = 240e6, enc = new TextEncoder(), dec = new TextDecoder();
const NVS = 0x9000, NVS_LEN = 0x5000;
let w = null, emu = 0, ledPtr = 0, nvsPtr = 0, nvsSum = 0, frames = -1, t0 = 0, running = false, plugged = false, stat = null;
const mem = () => new Uint8Array(w.memory.buffer);
const jit = createJitHost(() => w);
const imports = { env: { ...jit.imports, host_log: (p, n) => postMessage({ log: dec.decode(mem().slice(p, p + n)) }) } };
function withBytes(b, f) { const p = w.esp32sim_alloc(b.length); mem().set(b, p); try { return f(p, b.length); } finally { w.esp32sim_free(p, b.length); } }
const text = (o) => withBytes(enc.encode(JSON.stringify(o)), (p, n) => w.esp32sim_in_text(emu, p, n));

async function boot(m) {
  running = false;
  if (!w) {
    const r = await WebAssembly.instantiate(await (await fetch('./.build/run/esp32sim.wasm')).arrayBuffer(), imports);
    w = r.instance.exports;
    ledPtr = w.esp32sim_alloc(1536);
    nvsPtr = w.esp32sim_alloc(NVS_LEN);
  }
  if (emu) w.esp32sim_delete(emu);
  w.flipper_set_mac(parseInt(m.mac.slice(0, 4), 16), parseInt(m.mac.slice(4), 16));
  emu = withBytes(enc.encode('flipper'), (p, n) => w.esp32sim_new(p, n, 4, 0));
  if (!emu) throw new Error('Emulator startet nicht');
  w.esp32sim_set_jit(emu, 1);
  if (m.cpi > 1) w.esp32sim_set_approximate_jit_timing(emu, m.cpi, m.quantum || 512);
  ['rom', 'bootloader', 'ptable', 'app'].forEach((k, i) => {
    if (withBytes(new Uint8Array(m.files[k]), (p, n) => w.esp32sim_load(emu, i, p, n))) throw new Error('Datei passt nicht: ' + k);
  });
  if (m.nvs) withBytes(new Uint8Array(m.nvs), (p, n) => w.esp32sim_load_at(emu, NVS, p, n));
  if (w.esp32sim_boot(emu, 0)) throw new Error('Boot fehlgeschlagen');
  frames = -1; t0 = performance.now(); stat = null; running = plugged = true;
  postMessage({ booted: true });
  loop();
}

const chan = new MessageChannel();
chan.port1.onmessage = loop;
function loop() {
  if (!running) return;
  const start = performance.now();
  let cur = w.esp32sim_cycles(emu), target = (start - t0) / 1000 * HZ;
  // too slow for real time: run in slow motion instead of piling up a backlog
  if (target - cur > HZ * 0.1) { t0 = start - cur / HZ * 1000; target = cur + HZ * 0.02; }
  while (cur < target && performance.now() - start < 12) {
    const rc = w.esp32sim_run(emu, Math.min(target - cur, HZ * 0.004), Date.now());
    cur = w.esp32sim_cycles(emu);
    if (rc) { running = false; drain(); postMessage({ stopped: rc }); return; }
  }
  drain();
  const now = performance.now();
  if (!stat || now - stat.now > 1000) {
    const insns = w.esp32sim_insns(emu);
    if (stat) postMessage({ speed: (cur - stat.cur) / HZ / ((now - stat.now) / 1000), mips: (insns - stat.insns) / (now - stat.now) / 1000, load: stat.busy / (now - stat.now) });
    stat = { now, cur, insns, busy: 0 };
    saveNvs();
  }
  stat.busy += now - start;
  if (cur < target) chan.port2.postMessage(0);
  else setTimeout(loop, Math.max(1, Math.min(8, cur / HZ * 1000 - (performance.now() - t0))));
}
// The settings live in the page's storage, so they survive a reload like they survive a power cut.
function saveNvs() {
  if (!w.flipper_nvs(emu, nvsPtr)) return;
  const d = mem().slice(nvsPtr, nvsPtr + NVS_LEN);
  let h = 0; for (const b of d) h = (Math.imul(h, 31) + b) | 0;
  if (h !== nvsSum) { nvsSum = h; postMessage({ nvs: d }); }
}
function drain() {
  const n = w.esp32sim_out_take(emu);
  for (let i = 0; i < n; i++) {
    if (w.esp32sim_out_kind(emu, i) !== 1) continue;
    const p = w.esp32sim_out_ptr(emu, i), s = dec.decode(mem().slice(p, p + w.esp32sim_out_len(emu, i)));
    if (s.startsWith('{"t":"serial"')) { const m = JSON.parse(s); if (m.src === 'uart0') postMessage({ serial: m.data }); }
  }
  const f = w.flipper_leds(emu, ledPtr);
  if (f !== frames) { frames = f; const leds = mem().slice(ledPtr, ledPtr + 1536); postMessage({ leds, frames: f }, [leds.buffer]); }
}

onmessage = async ({ data: m }) => {
  try {
    if (m.op === 'boot') await boot(m);
    else if (!emu) return;
    else if (m.op === 'imu') w.flipper_imu(...m.v);
    else if (m.op === 'touch') w.flipper_touch(emu, m.pin, m.on ? 1 : 0);
    else if (m.op === 'key') text({ t: 'key', src: 'uart0', data: m.data });
    else if (m.op === 'off') { if (running) saveNvs(); running = false; plugged = false; }
    else if (m.op === 'pause') { if (!plugged || running === !m.on) return; running = !m.on; if (running) { t0 = performance.now() - w.esp32sim_cycles(emu) / HZ * 1000; stat = null; loop(); } }
  } catch (e) { running = false; postMessage({ log: '[worker] ' + e.message, stopped: 1 }); }
};
