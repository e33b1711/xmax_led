// The Flipper in 3D: turning it feeds the emulated BMI160, its LEDs come from the emulated firmware.
// Case frame (mm): x right, y down, z from the front backwards, as the reader sees the upright device.
// World: x right, y up, z towards the viewer.
const $ = (id) => document.getElementById(id);
const DEVICES = [['Tine', 'B03FD3510188'], ['Dagi', 'B03FD35C0C7C'], ['Beffi', '240AC45FDAB8'], ['Sissa', 'B03FD34809CC'], ['prototype', '20500D76BB58']];
const PINS = { A: 4, B: 13 };
const CPI = 4;                                   // average clock cycles per instruction of the emulated CPU

// ---------- Emulator ----------
const wk = new Worker('worker.js', { type: 'module' });
const ledState = new Float32Array(512 * 3);      // what is lit, smoothed over the temporal dithering
let ledNow = new Uint8Array(1536), powered = false, files = {}, frames = 0, lastFrames = 0, message = 'lädt …';
const get = async (u) => { const r = await fetch(u); if (!r.ok) throw new Error(u + ' fehlt, start.py neu starten'); return r.arrayBuffer(); };
const nvsKey = () => 'flipper-nvs-' + DEVICES[$('dev').value][1];
const loadNvs = () => { const s = localStorage.getItem(nvsKey()); return s ? Uint8Array.from(atob(s), (c) => c.charCodeAt(0)) : null; };
let bootId = 0;
async function boot() {
  const id = ++bootId;
  message = 'startet …';
  try {
    files.rom ||= await get('.build/run/esp32_rev300_rom.elf');
    files.bootloader ||= await get('.build/run/bootloader.bin');
    files.ptable ||= await get('.build/run/partitions.bin');
    const v = $('ver').value, app = await get('.build/run/fw/' + (v === 'lokal' ? 'lokal' : 'sanduhr-' + v) + '.bin');
    if (id !== bootId) return;                   // another start came in between
    powered = true; $('power').textContent = 'Stecker ziehen';
    wk.postMessage({ op: 'boot', files: { ...files, app }, mac: DEVICES[$('dev').value][1], nvs: loadNvs(), cpi: CPI, quantum: 1024 });
  } catch (e) { message = e.message; }
}
function off() { bootId++; powered = false; wk.postMessage({ op: 'off' }); ledNow = new Uint8Array(1536); $('power').textContent = 'Einstecken'; message = 'ohne Strom'; }
const con = $('con');
function print(s) {
  const end = con.scrollTop + con.clientHeight > con.scrollHeight - 30;
  con.textContent = (con.textContent + s.replace(/\r/g, '')).slice(-20000);
  if (end) con.scrollTop = con.scrollHeight;
}
wk.onmessage = ({ data: m }) => {
  if (m.nvs) { localStorage.setItem(nvsKey(), btoa(String.fromCharCode(...m.nvs))); return; }
  if (m.serial) print(m.serial);
  if (m.log) print(m.log + '\n');
  if (!powered) return;
  if (m.leds) { ledNow = m.leds; frames = m.frames; }
  if (m.speed !== undefined) { message = `Tempo ${Math.round(m.speed * 100)} %, ${Math.max(0, frames - lastFrames)} Bilder/s`; lastFrames = frames; }
  if (m.stopped) message = 'angehalten, siehe Konsole';
};
wk.onerror = (e) => { message = 'Emulator lädt nicht: ' + e.message; };
$('dev').innerHTML = DEVICES.map(([n], i) => `<option value="${i}">${n}</option>`).join('');
$('power').onclick = () => (powered ? off() : boot());
$('dev').onchange = boot; $('ver').onchange = boot;
$('wipe').onclick = () => { off(); setTimeout(() => { localStorage.removeItem(nvsKey()); boot(); }, 100); };
con.addEventListener('keydown', (e) => { if (e.key.length === 1 && !e.ctrlKey && !e.metaKey && !e.altKey) { e.preventDefault(); e.stopPropagation(); wk.postMessage({ op: 'key', data: e.key }); } });

// ---------- Touch pads: mouse on the 3D pad, buttons, keyboard ----------
const held = { A: new Set(), B: new Set() };
function touch(k, who, on) {
  const before = held[k].size > 0;
  if (on) held[k].add(who); else held[k].delete(who);
  const now = held[k].size > 0;
  if (now !== before) { wk.postMessage({ op: 'touch', pin: PINS[k], on: now }); $('t' + k).classList.toggle('on', now); }
}
for (const k of ['A', 'B']) {
  const b = $('t' + k);
  b.onpointerdown = (e) => { b.setPointerCapture(e.pointerId); touch(k, 'button', true); };
  b.onpointerup = b.onpointercancel = () => touch(k, 'button', false);
}
$('tAB').onclick = () => {
  for (const k of ['A', 'B']) touch(k, 'both', true);
  $('tAB').classList.add('on');
  setTimeout(() => { for (const k of ['A', 'B']) touch(k, 'both', false); $('tAB').classList.remove('on'); }, 6000);
};
const keyOf = (e) => ({ a: 'A', b: 'B' })[e.key.toLowerCase()];
addEventListener('keydown', (e) => { const k = keyOf(e); if (k && !e.repeat && !e.ctrlKey && !e.metaKey && e.target.tagName !== 'SELECT') touch(k, 'key', true); });
addEventListener('keyup', (e) => { const k = keyOf(e); if (k) touch(k, 'key', false); });
addEventListener('blur', () => { for (const k of ['A', 'B']) touch(k, 'key', false); });

// ---------- Quaternions [x, y, z, w] and vectors ----------
const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const qinv = (q) => [-q[0], -q[1], -q[2], q[3]];
const qnorm = (q) => { const l = Math.hypot(...q); return q.map((v) => v / l); };
const qaxis = (x, y, z, deg) => { const a = deg * Math.PI / 360, s = Math.sin(a); return [x * s, y * s, z * s, Math.cos(a)]; };
const qrot = (q, v) => qmul(qmul(q, [...v, 0]), qinv(q)).slice(0, 3);

// ---------- Motion of the device ----------
let q = [0, 0, 0, 1], qTarget = q;               // orientation case -> world
const pos = [0, 0], vel = [0, 0], posTarget = [0, 0];   // mm, held by a stiff spring: pulling it around shakes it
let shakeT = 1e9;
const SPRING = 2500, DAMP = 70;
let omega = [0, 0, 0], acc = [0, 0];             // deg/s and mm/s², world
function move(dt) {
  const n = Math.max(1, Math.ceil(dt / 0.004)), h = dt / n, a = [0, 0];
  for (let s = 0; s < n; s++) {
    shakeT += h;
    const sh = shakeT < 1.6 ? 26 * Math.sin(shakeT * 2 * Math.PI * 4.5) * Math.sin(Math.PI * shakeT / 1.6) : 0;
    for (let i = 0; i < 2; i++) {
      a[i] = SPRING * (posTarget[i] + (i ? 0.3 * sh : sh) - pos[i]) - DAMP * vel[i];
      vel[i] += a[i] * h; pos[i] += vel[i] * h;
    }
  }
  acc = a;
  // follow the target orientation smoothly
  let d = qmul(qTarget, qinv(q)); if (d[3] < 0) d = d.map((v) => -v);
  const ang = 2 * Math.acos(Math.min(1, d[3])), s = Math.sin(ang / 2), step = ang * (1 - Math.exp(-dt * 9));
  if (ang < 1e-4) { omega = [0, 0, 0]; return; }
  const ax = [d[0] / s, d[1] / s, d[2] / s];
  q = qnorm(qmul(qaxis(...ax, step * 180 / Math.PI), q));
  omega = ax.map((v) => v * step * 180 / Math.PI / Math.max(dt, 1e-3));
}
function feedImu() {
  // apparent gravity in g, then world -> case, then case -> sensor axes (default mounting in config.h
  // together with the display rotated by 180°, as the devices are built)
  const inv = qinv(q), toCase = (v) => { const r = qrot(inv, v); return [r[0], -r[1], -r[2]]; };
  const g = toCase([-acc[0] / 9810, -1 - acc[1] / 9810, 0]), w = toCase(omega);
  wk.postMessage({ op: 'imu', v: [g[0], -g[1], g[2], -w[0], w[1], -w[2]] });
}
const POSES = {
  up: () => [0, 0, 0, 1],
  flip: () => qnorm(qmul(qaxis(0, 0, 1, 179.9), qTarget)),
  side: () => qaxis(0, 0, 1, 90),
  flat: () => qaxis(1, 0, 0, -90),
};
for (const b of document.querySelectorAll('[data-pose]')) b.onclick = () => { qTarget = POSES[b.dataset.pose](); };
$('shake').onclick = () => { shakeT = 0; };

// ---------- Geometry ----------
const M = window.MASSE || { PW: 160, PL: 320, DEPTH: 36.4, Z_DIFF: 1.6, Z_BP: 33.4, BACK: 3, JACK: [80, 40], JACK_D: 8, SCREWS: [], VENTS: [], SCREW_HOLE: 3.4, VENT_D: 6 };
const { PW, PL } = M, ZB = M.Z_BP + M.BACK;
function box(x0, y0, z0, x1, y1, z1, out = []) {
  const p = [[x0, y0, z0], [x1, y0, z0], [x1, y1, z0], [x0, y1, z0], [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]];
  for (const t of [[0, 2, 1], [0, 3, 2], [4, 5, 6], [4, 6, 7], [0, 1, 5], [0, 5, 4], [2, 3, 7], [2, 7, 6], [1, 2, 6], [1, 6, 5], [0, 4, 7], [0, 7, 3]]) for (const i of t) out.push(...p[i]);
  return out;
}
function disc(cx, cy, z, r, out, n = 20) {
  for (let i = 0; i < n; i++) { const a = i / n * 2 * Math.PI, b = (i + 1) / n * 2 * Math.PI; out.push(cx, cy, z, cx + r * Math.cos(b), cy + r * Math.sin(b), z, cx + r * Math.cos(a), cy + r * Math.sin(a), z); }
  return out;
}
const turned = (v) => { const o = new Float32Array(v.length); for (let i = 0; i < v.length; i += 3) { o[i] = PW - v[i]; o[i + 1] = PL - v[i + 1]; o[i + 2] = v[i + 2]; } return o; };
let frame;
if (window.TEILE) {
  const b = Uint8Array.from(atob(window.TEILE.rahmen), (c) => c.charCodeAt(0)), a = new Float32Array(b.buffer), t = turned(a);
  frame = new Float32Array(a.length * 2); frame.set(a); frame.set(t, a.length);
} else {
  frame = [];
  box(-5, -5, 0, PW + 5, 0, M.DEPTH, frame); box(-5, PL, 0, PW + 5, PL + 5, M.DEPTH, frame);
  box(-5, 0, 0, 0, PL, M.DEPTH, frame); box(PW, 0, 0, PW + 5, PL, M.DEPTH, frame);
}
// back plate: the devices stand with the jack end down, i.e. turned by 180° against gehaeuse.scad
const holes = [], T = (p) => [PW - p[0], PL - p[1]];
for (const p of M.SCREWS) disc(...T(p), ZB + 0.1, M.SCREW_HOLE / 2, holes);
for (const p of M.VENTS) disc(...T(p), ZB + 0.1, M.VENT_D / 2, holes);
disc(...T(M.JACK), ZB + 0.15, M.JACK_D / 2, holes);
// pads outside on the back, about 10 cm above the lower end and 2 cm from the edge; A on the right seen from behind
const PAD = 10, PADS = { A: [26, 225], B: [PW - 26, 225] };
const pad = (k) => new Float32Array(box(PADS[k][0] - PAD, PADS[k][1] - PAD, ZB, PADS[k][0] + PAD, PADS[k][1] + PAD, ZB + 0.4));
const PARTS = [
  { col: [0.13, 0.33, 0.21], v: frame },
  { col: [0.86, 0.74, 0.55], v: box(0, 0, M.Z_BP, PW, PL, ZB) },
  { col: [0.12, 0.10, 0.08], v: holes },
  { col: [0.82, 0.50, 0.26], v: pad('A'), pad: 'A' },
  { col: [0.82, 0.50, 0.26], v: pad('B'), pad: 'B' },
  { col: [1, 1, 1], v: [0, 0, 0, PW, 0, 0, PW, PL, 0, 0, 0, 0, PW, PL, 0, 0, PL, 0].map((c, i) => (i % 3 === 2 ? M.Z_DIFF : c)), screen: true },
];

// ---------- WebGL ----------
const cv = $('c'), gl = cv.getContext('webgl', { antialias: true });
const VS = `attribute vec3 p; attribute vec3 n; uniform mat4 mvp; uniform mat3 rot; varying vec3 vn; varying vec2 uv;
void main(){ vn = rot * vec3(n.x, -n.y, -n.z); uv = p.xy / vec2(${PW.toFixed(1)}, ${PL.toFixed(1)}); gl_Position = mvp * vec4(p, 1.0); }`;
const FS = `precision highp float; varying vec3 vn; varying vec2 uv; uniform vec3 col; uniform float screen, room; uniform sampler2D led;
vec3 cell(vec2 c){ return texture2D(led, (clamp(c, vec2(0.0), vec2(15.0, 31.0)) + 0.5) / vec2(16.0, 32.0)).rgb; }
void main(){
  vec3 n = normalize(vn);
  float d = 0.42 + 0.55 * max(dot(n, normalize(vec3(-0.4, 0.7, 0.75))), 0.0) + 0.3 * max(dot(n, normalize(vec3(0.5, 0.3, -0.8))), 0.0);
  vec3 lin = pow(col, vec3(2.2)) * d * room;
  if (screen > 0.5) {
    vec2 g = uv * vec2(16.0, 32.0), c = floor(g), f = fract(g) - 0.5;
    float edge = max(abs(f.x), abs(f.y));
    vec3 own = cell(c), side = cell(c + vec2(sign(f.x), 0.0)) * smoothstep(0.25, 0.5, abs(f.x)) + cell(c + vec2(0.0, sign(f.y))) * smoothstep(0.25, 0.5, abs(f.y));
    vec3 e = own * own * (1.0 - 0.35 * dot(f, f) * 2.0) * (1.0 - 0.45 * smoothstep(0.42, 0.5, edge)) + side * side * 0.06;
    lin = vec3(0.86) * d * room * (1.0 - 0.10 * smoothstep(0.43, 0.5, edge)) * 0.8 + e;
  }
  gl_FragColor = vec4(pow(min(lin, vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
}`;
function shader(t, s) { const o = gl.createShader(t); gl.shaderSource(o, s); gl.compileShader(o); if (!gl.getShaderParameter(o, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(o)); return o; }
const prog = gl.createProgram(); gl.attachShader(prog, shader(gl.VERTEX_SHADER, VS)); gl.attachShader(prog, shader(gl.FRAGMENT_SHADER, FS)); gl.linkProgram(prog); gl.useProgram(prog);
const U = Object.fromEntries(['mvp', 'rot', 'col', 'screen', 'room', 'led'].map((n) => [n, gl.getUniformLocation(prog, n)]));
const aP = gl.getAttribLocation(prog, 'p'), aN = gl.getAttribLocation(prog, 'n');
const buffer = (d) => { const b = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.bufferData(gl.ARRAY_BUFFER, d, gl.STATIC_DRAW); return b; };
for (const p of PARTS) {
  const v = new Float32Array(p.v), n = new Float32Array(v.length);
  for (let i = 0; i < v.length; i += 9) {
    const a = [0, 1, 2].map((k) => v[i + 3 + k] - v[i + k]), b = [0, 1, 2].map((k) => v[i + 6 + k] - v[i + k]);
    const c = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], l = Math.hypot(...c) || 1;
    for (let k = 0; k < 9; k++) n[i + k] = p.screen ? [0, 0, -1][k % 3] : p.v === holes ? [0, 0, 1][k % 3] : c[k % 3] / l;
  }
  p.bp = buffer(v); p.bn = buffer(n); p.count = v.length / 3;
}
const tex = gl.createTexture(), texData = new Uint8Array(1536);
gl.bindTexture(gl.TEXTURE_2D, tex); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
// LED number in the chain -> cell as the reader sees it. Wiring as in config.h: top panel first, row 0
// from right to left, then alternating; the panels sit turned by 180° in the case.
const CELL = new Uint16Array(512);
for (let i = 0; i < 512; i++) { const y = i >> 4, k = i & 15, x = (y & 15) % 2 ? k : 15 - k; CELL[i] = (31 - y) * 16 + (15 - x); }
const CORR = [1, 255 / 176, 255 / 240];          // undo FastLED's colour correction for the real LEDs
let room = 0.35;
$('room').oninput = (e) => { room = e.target.value / 100; };
function uploadLeds(dt) {
  const f = 1 - Math.exp(-dt / 0.02);
  for (let i = 0; i < 512; i++) for (let c = 0; c < 3; c++) {
    const k = i * 3 + c; ledState[k] += (ledNow[k] - ledState[k]) * f;
    // the texture holds the square root of the light, the shader squares it again
    texData[CELL[i] * 3 + c] = Math.min(255, 255 * Math.sqrt(Math.min(1, ledState[k] / 255 * CORR[c] * 2.6)));
  }
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, 16, 32, 0, gl.RGB, gl.UNSIGNED_BYTE, texData);
}

// ---------- Camera ----------
let yaw = -18, pitch = 8, yawTo = yaw, pitchTo = pitch, dist = 760;
const camQ = () => qmul(qaxis(1, 0, 0, pitch), qaxis(0, 1, 0, -yaw));   // world -> view
$('cam').onclick = () => { const back = Math.cos(yawTo * Math.PI / 180) > 0; yawTo = back ? 162 : -18; pitchTo = 8; $('cam').textContent = back ? 'Vorderseite zeigen' : 'Rückseite zeigen'; };
const mul = (a, b) => { const o = new Float32Array(16); for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + j] * b[i * 4 + k]; o[i * 4 + j] = s; } return o; };
const cols = (r) => [r([1, 0, 0]), r([0, 1, 0]), r([0, 0, 1])];
let mvp = new Float32Array(16);
function matrices() {
  const c = camQ(), asp = cv.width / cv.height, f = 1 / Math.tan(0.3), z = dist * Math.max(1, 0.62 / asp);
  const view = (v) => qrot(c, v), base = ([x, y, zz]) => view(qrot(q, [x, -y, -zz]));
  const [X, Y, Z] = cols(base), o = base([-PW / 2, -PL / 2, -M.DEPTH / 2]), p = view([pos[0], pos[1], 0]);
  const mv = new Float32Array([...X, 0, ...Y, 0, ...Z, 0, o[0] + p[0], o[1] + p[1], o[2] + p[2] - z, 1]);
  const n = 20, far = 6000;
  mvp = mul(new Float32Array([f / asp, 0, 0, 0, 0, f, 0, 0, 0, 0, (far + n) / (n - far), -1, 0, 0, 2 * far * n / (n - far), 0]), mv);
}
function project(x, y, z) {                      // case mm -> CSS pixels
  const r = [0, 1, 3].map((j) => mvp[j] * x + mvp[4 + j] * y + mvp[8 + j] * z + mvp[12 + j]);
  return [(r[0] / r[2] + 1) / 2 * cv.clientWidth, (1 - r[1] / r[2]) / 2 * cv.clientHeight];
}
// Quads in screen space; the back is visible when its corners run clockwise there
const quad = (x0, y0, x1, y1, z) => [[x0, y0], [x1, y0], [x1, y1], [x0, y1]].map(([x, y]) => project(x, y, z));
const area = (p) => p.reduce((s, a, i) => { const b = p[(i + 1) % 4]; return s + a[0] * b[1] - b[0] * a[1]; }, 0);
const inside = (p, x, y) => { const s = Math.sign(area(p)); return p.every((a, i) => { const b = p[(i + 1) % 4]; return s * ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) >= 0; }); };
const backVisible = () => area(quad(0, 0, PW, PL, ZB)) < 0;
function hit(x, y) {
  if (backVisible()) for (const k of ['A', 'B']) { const [px, py] = PADS[k]; if (inside(quad(px - PAD, py - PAD, px + PAD, py + PAD, ZB), x, y)) return k; }
  const all = [...quad(-5, -5, PW + 5, PL + 5, 0), ...quad(-5, -5, PW + 5, PL + 5, ZB)];
  const xs = all.map((p) => p[0]), ys = all.map((p) => p[1]);
  return (inside(all.slice(0, 4), x, y) || inside(all.slice(4), x, y) || (x > Math.min(...xs) && x < Math.max(...xs) && y > Math.min(...ys) && y < Math.max(...ys) && Math.abs(area(all.slice(0, 4))) < 60000)) ? 'case' : null;
}

function draw() {
  const w = Math.round(cv.clientWidth * devicePixelRatio), h = Math.round(cv.clientHeight * devicePixelRatio);
  if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; }
  gl.viewport(0, 0, w, h);
  const bg = 0.035 + 0.13 * room; gl.clearColor(bg, bg * 1.06, bg * 1.12, 1);
  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT); gl.enable(gl.DEPTH_TEST);
  matrices();
  gl.uniformMatrix4fv(U.mvp, false, mvp);
  gl.uniformMatrix3fv(U.rot, false, new Float32Array(cols((v) => qrot(q, v)).flat()));
  gl.uniform1f(U.room, 0.03 + room * 1.0); gl.uniform1i(U.led, 0);
  for (const p of PARTS) {
    const on = p.pad && held[p.pad].size;
    gl.uniform3fv(U.col, on ? [1, 0.78, 0.45] : p.col); gl.uniform1f(U.screen, p.screen ? 1 : 0);
    gl.bindBuffer(gl.ARRAY_BUFFER, p.bp); gl.enableVertexAttribArray(aP); gl.vertexAttribPointer(aP, 3, gl.FLOAT, false, 0, 0);
    gl.bindBuffer(gl.ARRAY_BUFFER, p.bn); gl.enableVertexAttribArray(aN); gl.vertexAttribPointer(aN, 3, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLES, 0, p.count);
  }
  const back = backVisible();
  for (const k of ['A', 'B']) { const t = $('tag' + k), [x, y] = project(...PADS[k], ZB); t.style.display = back ? '' : 'none'; t.style.left = x + 'px'; t.style.top = y + 'px'; }
}

// ---------- Mouse ----------
let drag = null;
const ball = (x, y) => {                         // point on a trackball around the device, view coordinates
  const c = project(PW / 2, PL / 2, M.DEPTH / 2), r = 0.36 * Math.min(cv.clientWidth, cv.clientHeight);
  const v = [(x - c[0]) / r, (c[1] - y) / r], l = Math.hypot(...v);
  return l > 1 ? [v[0] / l, v[1] / l, 0] : [v[0], v[1], Math.sqrt(1 - l * l)];
};
cv.onpointerdown = (e) => {
  cv.setPointerCapture(e.pointerId);
  const h = hit(e.offsetX, e.offsetY);
  if (h === 'A' || h === 'B') { drag = { pad: h }; touch(h, 'mouse', true); return; }
  drag = e.shiftKey && h ? { move: true, x: e.offsetX, y: e.offsetY } : h ? { ball: ball(e.offsetX, e.offsetY) } : { cam: true, x: e.offsetX, y: e.offsetY };
  cv.classList.add('drag');
};
cv.onpointermove = (e) => {
  const x = e.offsetX, y = e.offsetY;
  if (!drag) { const h = hit(x, y); cv.classList.toggle('pad', h === 'A' || h === 'B'); return; }
  if (drag.pad) return;
  const inv = qinv(camQ());
  if (drag.ball) {
    const a = drag.ball, b = ball(x, y), ax = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], l = Math.hypot(...ax);
    if (l > 1e-6) { const deg = Math.atan2(l, a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) * 180 / Math.PI; qTarget = qnorm(qmul(qaxis(...qrot(inv, ax.map((v) => v / l)), deg * 1.3), qTarget)); drag.ball = b; }
  } else if (drag.move) {
    const k = dist / cv.clientHeight * 0.62, d = qrot(inv, [(x - drag.x) * k, (drag.y - y) * k, 0]);
    posTarget[0] = d[0]; posTarget[1] = d[1];
  } else { yaw -= (x - drag.x) * 0.4; pitch = Math.max(-85, Math.min(85, pitch + (y - drag.y) * 0.4)); yawTo = yaw; pitchTo = pitch; drag.x = x; drag.y = y; }
};
cv.onpointerup = cv.onpointercancel = () => { if (drag?.pad) touch(drag.pad, 'mouse', false); drag = null; posTarget[0] = posTarget[1] = 0; cv.classList.remove('drag'); };
cv.addEventListener('wheel', (e) => { e.preventDefault(); dist = Math.max(300, Math.min(2500, dist * Math.exp(e.deltaY * 0.001))); }, { passive: false });

// ---------- Main loop ----------
let last = performance.now();
function tick(now) {
  const dt = Math.min(0.05, Math.max(0.001, (now - last) / 1000)); last = now;
  yaw += (yawTo - yaw) * (1 - Math.exp(-dt * 8)); pitch += (pitchTo - pitch) * (1 - Math.exp(-dt * 8));
  move(dt);
  if (powered) feedImu();
  uploadLeds(dt); draw();
  $('stat').textContent = message;
  requestAnimationFrame(tick);
}
document.addEventListener('visibilitychange', () => wk.postMessage({ op: 'pause', on: document.hidden }));
const versions = await (await fetch('.build/run/versionen.json')).json();
$('ver').innerHTML = '<option value="lokal">lokaler Build</option>' + versions.map((v) => `<option>${v}</option>`).join('');
if (versions.length) $('ver').value = versions[0];
requestAnimationFrame(tick);
boot();
// for tests from the console
window.flipper = { cells: () => { const o = new Uint8Array(512); for (let i = 0; i < 512; i++) o[CELL[i]] = Math.max(ledNow[i * 3], ledNow[i * 3 + 1], ledNow[i * 3 + 2]); return Array.from(o); }, project, pads: PADS, zBack: ZB };
