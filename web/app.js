import { PRESETS } from './presets.js';
import { STYLES, analyse as aiAnalyse, suggest as aiSuggest } from './assistant.js';
import { parseCommand, fmtTime, describeFx } from './commands.js';

// ---------- estado ----------
const DEFAULTS = {
  inputDb: 0, outputDb: 0, mix: 1, bypass: false, bpm: 120, tuneKey: 0,
  ...PRESETS[0].values,   // preset Padrão (calibrado)
};
const STORE_KEY = 'aura-vocal-settings-v3';   // v3: TUNE e presets por demo
let settings = { ...DEFAULTS };
let presetIndex = 0;
try {
  const saved = JSON.parse(localStorage.getItem(STORE_KEY) || 'null');
  if (saved && saved.settings) { settings = { ...DEFAULTS, ...saved.settings, bypass: false }; presetIndex = saved.preset | 0; }
} catch { /* sem armazenamento */ }

const save = () => { try { localStorage.setItem(STORE_KEY, JSON.stringify({ settings, preset: presetIndex })); } catch { /* ignora */ } };

const pct = (v) => `${Math.round(v * 100)}%`;
const db = (v) => `${v > 0 ? '+' : ''}${v.toFixed(1)} dB`;

// ---------- SVG ----------
const NS = 'http://www.w3.org/2000/svg';
const el = (tag, attrs = {}, parent) => {
  const e = document.createElementNS(NS, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  if (parent) parent.appendChild(e);
  return e;
};
const rad = (deg) => (deg * Math.PI) / 180;
const pt = (cx, cy, r, deg) => [cx + r * Math.sin(rad(deg)), cy - r * Math.cos(rad(deg))];
const arcPath = (cx, cy, r, a0, a1) => {
  if (a1 - a0 < 0.01) return '';
  const [x0, y0] = pt(cx, cy, r, a0), [x1, y1] = pt(cx, cy, r, a1);
  return `M${x0.toFixed(2)} ${y0.toFixed(2)} A${r} ${r} 0 ${a1 - a0 > 180 ? 1 : 0} 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
};

// gradientes compartilhados
(() => {
  const svg = el('svg', { width: 0, height: 0, style: 'position:absolute', 'aria-hidden': 'true' });
  const defs = el('defs', {}, svg);
  const lin = (id, stops, x2 = 0, y2 = 1) => {
    const g = el('linearGradient', { id, x1: 0, y1: 0, x2, y2 }, defs);
    stops.forEach(([o, c]) => el('stop', { offset: o, 'stop-color': c }, g));
  };
  lin('kBody', [[0, '#47464b'], [1, '#111113']]);
  lin('kTop', [[0, '#35343a'], [1, '#18181a']]);
  lin('kBezel', [[0, '#5a5960'], [1, '#0d0d0f']]);
  const rg = el('radialGradient', { id: 'kGold', cx: '0.33', cy: '0.28', r: '0.95' }, defs);
  [[0, '#f8e2a2'], [0.45, '#c79d4c'], [1, '#5e4416']].forEach(([o, c]) => el('stop', { offset: o, 'stop-color': c }, rg));
  document.body.prepend(svg);
})();

const A0 = 225, A1 = 495;

class Knob {
  constructor({ key, name, min = 0, max = 1, def, format = pct, tip, big = false, onChange }) {
    Object.assign(this, { key, min, max, def, format, big, onChange });
    this.box = document.createElement('div');
    this.box.className = 'knob-box' + (big ? ' magic' : '');
    this.box.title = tip || '';

    const size = big ? 250 : 64;
    this.knob = document.createElement('div');
    this.knob.className = 'knob';
    this.knob.tabIndex = 0;
    this.knob.setAttribute('role', 'slider');
    this.knob.setAttribute('aria-label', name);
    this.knob.setAttribute('aria-valuemin', min);
    this.knob.setAttribute('aria-valuemax', max);
    const svg = el('svg', { width: size, height: size, viewBox: `0 0 ${size} ${size}` });
    this.knob.appendChild(svg);
    const c = size / 2;

    if (big) {
      const R = c - 24;
      this.ticks = [];
      for (let i = 0; i <= 10; i++) {
        const a = A0 + (A1 - A0) * (i / 10);
        const [x0, y0] = pt(c, c, R + 5, a), [x1, y1] = pt(c, c, R + 11, a), [tx, ty] = pt(c, c, R + 20, a);
        const line = el('line', { x1: x0, y1: y0, x2: x1, y2: y1, 'stroke-width': 1.6 }, svg);
        const txt = el('text', { x: tx, y: ty + 4, 'text-anchor': 'middle', 'font-size': 11, 'font-weight': 700, 'font-family': 'inherit' }, svg);
        txt.textContent = i;
        this.ticks.push([line, txt, i / 10]);
      }
      this.glow = el('path', { fill: 'none', stroke: 'rgba(212,172,94,.25)', 'stroke-width': 7, 'stroke-linecap': 'round' }, svg);
      this.arc = el('path', { fill: 'none', stroke: '#d4ac5e', 'stroke-width': 2.5, 'stroke-linecap': 'round' }, svg);
      el('circle', { cx: c, cy: c + 6, r: R, fill: 'rgba(0,0,0,.6)' }, svg);
      el('circle', { cx: c, cy: c, r: R, fill: 'url(#kBezel)' }, svg);
      const r = R * 0.84;
      el('circle', { cx: c, cy: c, r, fill: 'url(#kGold)' }, svg);
      for (let rr = r * 0.12, k = 0; rr < r; rr += 2, k++)
        el('circle', { cx: c, cy: c, r: rr, fill: 'none', stroke: k % 2 ? 'rgba(255,255,255,.05)' : 'rgba(0,0,0,.05)', 'stroke-width': 1 }, svg);
      el('circle', { cx: c, cy: c, r, fill: 'none', stroke: 'rgba(0,0,0,.5)', 'stroke-width': 1.5 }, svg);
      this.pointer = el('g', {}, svg);
      el('line', { x1: c, y1: c - r * 0.42, x2: c, y2: c - r * 0.9, stroke: '#2a1d08', 'stroke-width': 5, 'stroke-linecap': 'round' }, this.pointer);
    } else {
      const R = c - 3;
      el('path', { d: arcPath(c, c, R, A0, A1), fill: 'none', stroke: '#2a292c', 'stroke-width': 3, 'stroke-linecap': 'round' }, svg);
      this.arc = el('path', { fill: 'none', stroke: '#d4ac5e', 'stroke-width': 3, 'stroke-linecap': 'round' }, svg);
      const cap = R * 0.76;
      el('circle', { cx: c, cy: c + 3, r: cap, fill: 'rgba(0,0,0,.55)' }, svg);
      el('circle', { cx: c, cy: c, r: cap, fill: 'url(#kBody)' }, svg);
      for (let i = 0; i < 36; i++) {
        const a = i * 10, [x0, y0] = pt(c, c, cap * 0.86, a), [x1, y1] = pt(c, c, cap, a);
        el('line', { x1: x0, y1: y0, x2: x1, y2: y1, stroke: 'rgba(0,0,0,.45)', 'stroke-width': 1 }, svg);
      }
      const top = cap * 0.72;
      el('circle', { cx: c, cy: c, r: top, fill: 'url(#kTop)', stroke: 'rgba(255,255,255,.07)' }, svg);
      this.pointer = el('g', {}, svg);
      el('line', { x1: c, y1: c - top * 0.25, x2: c, y2: c - cap * 0.92, stroke: '#e8e4dc', 'stroke-width': 2.2, 'stroke-linecap': 'round' }, this.pointer);
    }
    this.size = size; this.c = c;

    const label = document.createElement('div'); label.className = 'knob-name'; label.textContent = name;
    this.valueEl = document.createElement('div'); this.valueEl.className = 'knob-value';
    this.box.append(this.knob, label, this.valueEl);

    this.bindEvents();
    this.set(settings[key], false);
  }

  norm(v) { return (v - this.min) / (this.max - this.min); }

  set(v, notify = true) {
    v = Math.min(this.max, Math.max(this.min, v));
    this.value = v;
    const p = this.norm(v), ang = A0 + p * (A1 - A0), c = this.c;
    this.pointer.setAttribute('transform', `rotate(${ang} ${c} ${c})`);
    if (this.big) {
      const R = c - 24 + 1.5, d = arcPath(c, c, R, A0, ang);
      this.arc.setAttribute('d', d); this.glow.setAttribute('d', d);
      for (const [line, txt, tp] of this.ticks) {
        const col = tp <= p + 0.001 ? '#d4ac5e' : 'rgba(139,135,128,.6)';
        line.setAttribute('stroke', col); txt.setAttribute('fill', col);
      }
    } else {
      this.arc.setAttribute('d', arcPath(c, c, c - 3, A0, ang));
    }
    this.valueEl.textContent = this.format(v);
    this.knob.setAttribute('aria-valuenow', v.toFixed(3));
    this.knob.setAttribute('aria-valuetext', this.format(v));
    if (notify && this.onChange) this.onChange(this.key, v);
  }

  bindEvents() {
    const range = this.max - this.min, sens = this.big ? 320 : 200;
    let startY = 0, startV = 0;
    this.knob.addEventListener('pointerdown', (e) => {
      this.knob.setPointerCapture(e.pointerId);
      startY = e.clientY; startV = this.value;
      e.preventDefault();
      this.knob.focus();
    });
    this.knob.addEventListener('pointermove', (e) => {
      if (!this.knob.hasPointerCapture(e.pointerId)) return;
      const fine = e.shiftKey ? 0.2 : 1;
      this.set(startV + ((startY - e.clientY) / sens) * range * fine);
    });
    this.knob.addEventListener('dblclick', () => this.set(this.def));
    this.knob.addEventListener('wheel', (e) => {
      if (document.activeElement !== this.knob) return;   // só gira com a roda depois de clicar no knob
      e.preventDefault(); this.set(this.value - Math.sign(e.deltaY) * range * 0.02); }, { passive: false });
    this.knob.addEventListener('keydown', (e) => {
      const step = range * (e.shiftKey ? 0.005 : 0.02);
      if (e.key === 'ArrowUp' || e.key === 'ArrowRight') { this.set(this.value + step); e.preventDefault(); }
      if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') { this.set(this.value - step); e.preventDefault(); }
      if (e.key === 'Home') this.set(this.min);
      if (e.key === 'End') this.set(this.max);
    });
  }
}

// ---------- montagem da interface ----------
const knobs = {};
const onKnob = (key, v) => { settings[key] = v; pushSettings(); save(); };
const add = (slot, opts) => { const k = new Knob({ ...opts, def: DEFAULTS[opts.key], onChange: onKnob }); knobs[opts.key] = k; document.getElementById(slot).appendChild(k.box); };

add('magicSlot', { key: 'magic', name: 'MAGIC', big: true, format: (v) => (v * 10).toFixed(1), tip: 'Um knob faz tudo: gira limpeza, tom, compressão e ambiência juntos. 0 = voz crua, 10 = tratamento completo.' });
add('inputSlot', { key: 'inputDb', name: 'INPUT', min: -24, max: 24, format: db, tip: 'Ganho de entrada. Ajuste até o medidor IN ficar no amarelo nos trechos mais fortes.' });
add('outputSlot', { key: 'outputDb', name: 'OUTPUT', min: -24, max: 24, format: db, tip: 'Volume final.' });
add('secClean', { key: 'clean', name: 'CLEAN', tip: 'Corta graves sujos e reduz o ruído do ambiente entre as frases.' });
add('secClean', { key: 'deess', name: 'DE-ESS', tip: 'Suaviza o "sss" e o "ch" agressivos.' });
add('secTune', { key: 'tune', name: 'TUNE', tip: 'Afinação automática: puxa a voz para a nota certa. Pouco = natural, muito = efeito robótico do trap.' });
add('secTone', { key: 'clarity', name: 'CLARITY', tip: 'Tira o som abafado (embolado) e deixa a voz mais nítida.' });
add('secTone', { key: 'warmth', name: 'WARMTH', tip: 'Dá corpo e calor nos graves da voz.' });
add('secTone', { key: 'presence', name: 'PRESENCE', tip: 'Traz a voz pra frente da mix.' });
add('secTone', { key: 'air', name: 'AIR', tip: 'Brilho e ar nos agudos.' });
add('secControl', { key: 'comp', name: 'COMP', tip: 'Compressão: deixa o volume da voz mais constante.' });
add('secControl', { key: 'density', name: 'DENSITY', tip: 'Saturação suave: voz mais encorpada e densa.' });
add('secSpace', { key: 'reverb', name: 'REVERB', tip: 'Ambiência (reverb) sem embolar a voz.' });
add('secSpace', { key: 'delay', name: 'DELAY', tip: 'Ecos ping-pong sincronizados ao BPM.' });
add('secMaster', { key: 'mix', name: 'MIX', tip: 'Mistura entre a voz original e a tratada.' });

const presetSel = document.getElementById('preset');
PRESETS.forEach((p, i) => presetSel.add(new Option(p.name, i)));
presetSel.value = presetIndex;

const keySel = document.getElementById('tuneKey');
keySel.add(new Option('Cromático', 0));
['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'].forEach((n, i) => {
  keySel.add(new Option(`${n} maior`, 1 + i * 2));
  keySel.add(new Option(`${n} menor`, 2 + i * 2));
});
keySel.value = settings.tuneKey || 0;
keySel.addEventListener('change', () => { settings.tuneKey = +keySel.value; pushSettings(); save(); });

const delaySel = document.getElementById('delayDiv');
delaySel.value = settings.delayDiv;
delaySel.addEventListener('change', () => { settings.delayDiv = +delaySel.value; pushSettings(); save(); });

function applyPreset(i) {
  presetIndex = (i + PRESETS.length) % PRESETS.length;
  presetSel.value = presetIndex;
  const v = PRESETS[presetIndex].values;
  for (const [k, val] of Object.entries(v)) {
    settings[k] = val;
    if (knobs[k]) knobs[k].set(val, false);
  }
  delaySel.value = settings.delayDiv;
  pushSettings(); save();
}
presetSel.addEventListener('change', () => applyPreset(+presetSel.value));
document.getElementById('prevPreset').onclick = () => applyPreset(presetIndex - 1);
document.getElementById('nextPreset').onclick = () => applyPreset(presetIndex + 1);

const bypassBtn = document.getElementById('bypass');
bypassBtn.onclick = () => {
  settings.bypass = !settings.bypass;
  bypassBtn.setAttribute('aria-pressed', settings.bypass);
  pushSettings();
};

const bpmInput = document.getElementById('bpm');
bpmInput.value = settings.bpm;
bpmInput.addEventListener('change', () => {
  settings.bpm = Math.min(300, Math.max(30, +bpmInput.value || 120));
  bpmInput.value = settings.bpm;
  pushSettings(); save();
});

// medidores LED
const makeLeds = (id) => {
  const box = document.getElementById(id), leds = [];
  for (let i = 0; i < 26; i++) {
    const segDb = -48 + 48 * (i + 1) / 26;
    const led = document.createElement('i');
    led.style.background = segDb > -3 ? '#e0453a' : segDb > -12 ? '#e6b84c' : '#7cc96f';
    box.appendChild(led); leds.push([led, segDb]);
  }
  return { leds, level: 0, peak: 0, hold: 0 };
};
const meterIn = makeLeds('meterIn'), meterOut = makeLeds('meterOut');
const drawLeds = (m, v) => {
  m.level = Math.max(v, m.level * 0.86);
  if (m.level >= m.peak) { m.peak = m.level; m.hold = 30; } else if (--m.hold < 0) m.peak *= 0.95;
  const d = 20 * Math.log10(m.level + 1e-9), pd = 20 * Math.log10(m.peak + 1e-9), seg = 48 / 26;
  for (const [led, segDb] of m.leds) led.classList.toggle('on', d >= segDb - seg || (Math.abs(pd - segDb) < seg && pd > -47));
};

// VU
const vuCanvas = document.getElementById('vu'), vu = vuCanvas.getContext('2d');
let vuPos = 0;
const vuToPos = (dB) => Math.sqrt(Math.min(20, Math.max(0, dB)) / 20);
function drawVu() {
  const W = vuCanvas.width, H = vuCanvas.height, s = W / 300;
  vu.setTransform(s, 0, 0, s, 0, 0);
  const w = 300, h = H / s;
  vu.clearRect(0, 0, w, h);
  vu.fillStyle = '#070708'; roundRect(0, 0, w, h, 8); vu.fill();
  const fx = 10, fy = 10, fw = w - 20, fh = h - 20;
  const g = vu.createRadialGradient(fx + fw / 2, fy + fh * 0.35, 10, fx + fw / 2, fy + fh * 0.35, fw * 0.75);
  g.addColorStop(0, '#f6e7bb'); g.addColorStop(1, '#b3954f');
  vu.fillStyle = g; roundRect(fx, fy, fw, fh, 4); vu.fill();

  vu.save(); roundRect(fx, fy, fw, fh, 4); vu.clip();
  const px = fx + fw / 2, py = fy + fh + fh * 0.18, R = fh * 0.86;
  const angFor = (p) => rad(-48 + p * 96);
  const at = (r, a) => [px + r * Math.sin(a), py - r * Math.cos(a)];
  const arc = (a0, a1, col, lw) => { vu.beginPath(); vu.arc(px, py, R, a0 - Math.PI / 2, a1 - Math.PI / 2); vu.strokeStyle = col; vu.lineWidth = lw; vu.stroke(); };
  arc(angFor(0), angFor(vuToPos(10)), '#2b2418', 1.5);
  arc(angFor(vuToPos(10)), angFor(1), '#b8342a', 4);
  vu.font = '700 11px Segoe UI, system-ui, sans-serif'; vu.textAlign = 'center'; vu.textBaseline = 'middle';
  for (const d of [0, 1, 2, 3, 5, 7, 10, 15, 20]) {
    const a = angFor(vuToPos(d)); const col = d >= 10 ? '#a32b22' : '#2b2418';
    const [x0, y0] = at(R, a), [x1, y1] = at(R + 7, a), [tx, ty] = at(R + 17, a);
    vu.strokeStyle = col; vu.lineWidth = 1.5; vu.beginPath(); vu.moveTo(x0, y0); vu.lineTo(x1, y1); vu.stroke();
    vu.fillStyle = col; vu.fillText(d, tx, ty);
  }
  vu.fillStyle = '#3a3020'; vu.font = '700 12px Segoe UI, system-ui, sans-serif';
  vu.fillText('GR  dB', fx + fw / 2, fy + fh * 0.48 + 9);
  vu.font = '10px Segoe UI, system-ui, sans-serif'; vu.fillText('AURA', fx + fw / 2, fy + fh * 0.62 + 7);
  const a = angFor(vuPos), [nx, ny] = at(R + 4, a);
  vu.strokeStyle = 'rgba(0,0,0,.15)'; vu.lineWidth = 2; vu.beginPath(); vu.moveTo(px + 3, py + 2); vu.lineTo(nx + 3, ny + 2); vu.stroke();
  vu.strokeStyle = '#17130d'; vu.lineWidth = 1.6; vu.beginPath(); vu.moveTo(px, py); vu.lineTo(nx, ny); vu.stroke();
  const glass = vu.createLinearGradient(0, fy, 0, fy + fh / 2);
  glass.addColorStop(0, 'rgba(255,255,255,.18)'); glass.addColorStop(1, 'rgba(255,255,255,0)');
  vu.fillStyle = glass; vu.fillRect(fx, fy, fw, fh / 2);
  vu.restore();
}
function roundRect(x, y, w, h, r) { vu.beginPath(); vu.roundRect(x, y, w, h, r); }

let meters = { in: 0, out: 0, gr: 0 };
function frame() {
  const t = vuToPos(meters.gr);
  vuPos += (t - vuPos) * (t > vuPos ? 0.35 : 0.12);
  drawVu();
  drawLeds(meterIn, meters.in);
  drawLeds(meterOut, meters.out);
  drawWave();
  meters = { in: 0, out: 0, gr: meters.gr * 0.9 };
  requestAnimationFrame(frame);
}
requestAnimationFrame(frame);

// ---------- áudio ----------
const statusEl = document.getElementById('status');
const micBtn = document.getElementById('micBtn'), playBtn = document.getElementById('playBtn'), exportBtn = document.getElementById('exportBtn');
let ctx = null, node = null, micStream = null, micSource = null;
let fileBuffer = null, fileName = 'voz', fileSource = null, playing = false, startedAt = 0, offset = 0;

function pushSettings() { if (node) node.port.postMessage({ settings: { ...settings } }); }

async function ensureAudio() {
  if (!ctx) {
    ctx = new AudioContext({ latencyHint: 'interactive' });
    await ctx.audioWorklet.addModule('aura-worklet.js');
    node = new AudioWorkletNode(ctx, 'aura-vocal', {
      numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
      processorOptions: { settings: { ...settings }, regions },
    });
    node.port.onmessage = (e) => {
      if (e.data.meters) {
        meters.in = Math.max(meters.in, e.data.meters.in);
        meters.out = Math.max(meters.out, e.data.meters.out);
        meters.gr = Math.max(meters.gr, e.data.meters.gr);
      }
    };
    node.connect(ctx.destination);
  }
  if (ctx.state === 'suspended') await ctx.resume();
}

function stopFile() {
  if (fileSource) { try { fileSource.stop(); } catch { /* já parado */ } fileSource.disconnect(); fileSource = null; }
  if (playing) offset += ctx.currentTime - startedAt;
  playing = false;
  if (node) node.port.postMessage({ play: { playing: false } });
  playBtn.textContent = '▶ Tocar';
}

function stopMic() {
  if (micSource) micSource.disconnect();
  if (micStream) micStream.getTracks().forEach((t) => t.stop());
  micSource = micStream = null;
  micBtn.classList.remove('active');
  micBtn.textContent = '🎙 Ao vivo';
}

// ---------- gravação ----------
const recBtn = document.getElementById('recBtn');
let recNode = null, recSink = null, recSource = null, recStream = null, recChunks = [], recStart = 0, recTimer = null;
const MIC_OPTS = { audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } };

recBtn.onclick = async () => {
  if (recNode) { recNode.port.postMessage('flush'); return; }   // parar: esvazia o buffer e finaliza
  try {
    await ensureAudio();
    stopFile();
    const stream = micStream || await navigator.mediaDevices.getUserMedia(MIC_OPTS);
    recStream = micStream ? null : stream;            // só fecha o microfone se foi aberto aqui
    recSource = ctx.createMediaStreamSource(stream);
    recNode = new AudioWorkletNode(ctx, 'aura-recorder', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [1] });
    recSink = ctx.createGain(); recSink.gain.value = 0;  // mantém o gravador ativo sem tocar nada
    recChunks = [];
    recNode.port.onmessage = (e) => {
      if (e.data instanceof Float32Array) recChunks.push(e.data);
      else if (e.data === 'done') finishRecording();
    };
    recSource.connect(recNode); recNode.connect(recSink); recSink.connect(ctx.destination);
    recStart = performance.now();
    recBtn.classList.add('recording');
    const tick = () => {
      const s = Math.floor((performance.now() - recStart) / 1000);
      recBtn.textContent = `■ Parar ${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
    };
    tick(); recTimer = setInterval(tick, 250);
    statusEl.textContent = micStream
      ? 'Gravando (e ouvindo a voz tratada ao vivo).'
      : 'Gravando... cante ou fale no microfone e aperte Parar quando terminar.';
  } catch (err) {
    cleanupRecording();
    statusEl.textContent = 'Não foi possível gravar: ' + (err.message || err.name);
  }
};

function cleanupRecording() {
  clearInterval(recTimer); recTimer = null;
  if (recSource) recSource.disconnect();
  if (recNode) recNode.disconnect();
  if (recSink) recSink.disconnect();
  if (recStream) recStream.getTracks().forEach((t) => t.stop());
  recNode = recSink = recSource = recStream = null;
  recBtn.classList.remove('recording');
  recBtn.textContent = '⏺ Gravar';
}

function finishRecording() {
  const total = recChunks.reduce((a, c) => a + c.length, 0);
  cleanupRecording();
  if (total < ctx.sampleRate * 0.3) { recChunks = []; statusEl.textContent = 'A gravação ficou curta demais. Tente de novo.'; return; }
  const buf = ctx.createBuffer(1, total, ctx.sampleRate);
  const d = buf.getChannelData(0);
  let o = 0;
  for (const c of recChunks) { d.set(c, o); o += c.length; }
  recChunks = [];
  fileBuffer = buf;
  newTimeline();
  fileName = 'gravacao-' + new Date().toISOString().slice(0, 16).replace(/[:T]/g, '-');
  offset = 0;
  playBtn.disabled = false; exportBtn.disabled = false;
  statusEl.textContent = `Gravação pronta (${buf.duration.toFixed(1)} s). Aperte Tocar para ouvir com o AURA e Exportar WAV para baixar.`;
}

micBtn.onclick = async () => {
  if (recNode && !recStream) { recNode.port.postMessage('flush'); }   // a gravação usa este microfone: finaliza antes
  if (micStream) { stopMic(); statusEl.textContent = 'Microfone desligado.'; return; }
  try {
    await ensureAudio();
    stopFile();
    micStream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    micSource = ctx.createMediaStreamSource(micStream);
    micSource.connect(node);
    micBtn.classList.add('active');
    micBtn.textContent = '■ Parar microfone';
    statusEl.textContent = 'Microfone ao vivo. Use fones de ouvido para evitar microfonia.';
  } catch (err) {
    statusEl.textContent = 'Não foi possível acessar o microfone: ' + (err.message || err.name);
  }
};

document.getElementById('fileInput').addEventListener('change', async (e) => {
  const file = e.target.files[0];
  if (!file) return;
  try {
    await ensureAudio();
    stopMic(); stopFile();
    statusEl.textContent = 'Carregando ' + file.name + '...';
    fileBuffer = await ctx.decodeAudioData(await file.arrayBuffer());
    newTimeline();
    fileName = file.name.replace(/\.[^.]+$/, '');
    offset = 0;
    playBtn.disabled = false; exportBtn.disabled = false;
    statusEl.textContent = `${file.name} (${fileBuffer.duration.toFixed(1)} s). Aperte Tocar e compare com o BYPASS.`;
    play();
  } catch (err) {
    statusEl.textContent = 'Não consegui abrir esse arquivo de áudio.';
  }
  e.target.value = '';
});

function play() {
  if (!fileBuffer) return;
  fileSource = ctx.createBufferSource();
  fileSource.buffer = fileBuffer;
  fileSource.loop = true;
  fileSource.connect(node);
  offset = offset % fileBuffer.duration;
  fileSource.start(0, offset);
  startedAt = ctx.currentTime;
  playing = true;
  node.port.postMessage({ play: { playing: true, startedAt, offset, duration: fileBuffer.duration } });
  playBtn.textContent = '❚❚ Pausar';
}

playBtn.onclick = async () => {
  if (recNode) return;
  await ensureAudio();
  if (playing) stopFile(); else { stopMic(); play(); }
};

exportBtn.onclick = async () => {
  if (!fileBuffer) return;
  exportBtn.disabled = true;
  statusEl.textContent = 'Processando a voz...';
  try {
    const sr = fileBuffer.sampleRate, tail = Math.round(sr * 3);
    const off = new OfflineAudioContext(2, fileBuffer.length + tail, sr);
    await off.audioWorklet.addModule('aura-worklet.js');
    const n = new AudioWorkletNode(off, 'aura-vocal', {
      numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
      processorOptions: { settings: { ...settings, bypass: false }, regions, offlineTimeline: true },
    });
    const src = off.createBufferSource();
    src.buffer = fileBuffer;
    src.connect(n); n.connect(off.destination);
    src.start();
    const rendered = await off.startRendering();
    const blob = encodeWav(rendered);
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = `${fileName} - AURA.wav`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
    statusEl.textContent = 'Pronto! O arquivo tratado foi baixado.';
  } catch (err) {
    statusEl.textContent = 'Falha ao exportar: ' + (err.message || err);
  }
  exportBtn.disabled = false;
};


// ---------- comando de texto e efeitos por trecho ----------
let regions = [];            // [{ start, end, fx }]
let selection = null;        // { a, b } em segundos
let peaks = null;
const wave = document.getElementById('wave'), timeline = document.getElementById('timeline');
const selInfo = document.getElementById('selInfo'), selClear = document.getElementById('selClear');
const cmdInput = document.getElementById('cmdInput'), cmdReply = document.getElementById('cmdReply'), regionList = document.getElementById('regionList');

function pushRegions() { if (node) node.port.postMessage({ regions }); }

function newTimeline() {     // arquivo/gravação nova: zera trechos e calcula a forma de onda
  regions = []; selection = null; pushRegions(); renderRegions(); updateSelInfo();
  const d = fileBuffer.getChannelData(0), n = 1200, step = Math.max(1, Math.floor(d.length / n));
  peaks = new Float32Array(n);
  for (let i = 0; i < n; i++) { let m = 0; for (let j = i * step; j < Math.min(d.length, (i + 1) * step); j++) m = Math.max(m, Math.abs(d[j])); peaks[i] = m; }
  timeline.hidden = false;
}

const playPos = () => (!fileBuffer ? 0 : playing ? (ctx.currentTime - startedAt + offset) % fileBuffer.duration : offset % fileBuffer.duration);

function drawWave() {
  if (!fileBuffer || !peaks || timeline.hidden) return;
  const w = wave.clientWidth, h = wave.clientHeight, dpr = window.devicePixelRatio || 1;
  if (wave.width !== Math.round(w * dpr)) { wave.width = Math.round(w * dpr); wave.height = Math.round(h * dpr); }
  const g = wave.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, w, h);
  const dur = fileBuffer.duration, X = (t) => (t / dur) * w;
  for (const rg of regions) {
    const a = X(Math.max(0, rg.start)), b = X(Math.min(dur, rg.end));
    g.fillStyle = 'rgba(212,172,94,.22)'; g.fillRect(a, 0, b - a, h);
    g.fillStyle = '#d4ac5e'; g.font = '600 11px Segoe UI, system-ui, sans-serif'; g.fillText(describeFx(rg.fx), a + 4, 13);
  }
  if (selection) { const a = X(selection.a), b = X(selection.b); g.fillStyle = 'rgba(255,255,255,.14)'; g.fillRect(a, 0, b - a, h); g.strokeStyle = 'rgba(255,255,255,.6)'; g.strokeRect(a + .5, .5, b - a - 1, h - 1); }
  g.fillStyle = '#8b8780';
  const max = Math.max(1e-6, ...peaks);
  for (let x = 0; x < w; x++) { const p = peaks[Math.floor((x / w) * peaks.length)] / max, y = p * (h / 2 - 4); g.fillRect(x, h / 2 - y, 1, y * 2 + 1); }
  g.fillStyle = '#e8e4dc'; g.fillRect(X(playPos()), 0, 2, h);
}

function updateSelInfo() {
  selInfo.textContent = selection ? `Trecho selecionado: ${fmtTime(selection.a)} → ${fmtTime(selection.b)}` : 'Arraste sobre a onda para selecionar um trecho (clique para ir até um ponto).';
  selClear.hidden = !selection;
}
selClear.onclick = () => { selection = null; updateSelInfo(); };

let dragFrom = null;
wave.addEventListener('pointerdown', (e) => { if (!fileBuffer) return; wave.setPointerCapture(e.pointerId); dragFrom = e.offsetX; });
wave.addEventListener('pointermove', (e) => {
  if (dragFrom === null || !wave.hasPointerCapture(e.pointerId)) return;
  const dur = fileBuffer.duration, w = wave.clientWidth;
  const a = Math.max(0, Math.min(dragFrom, e.offsetX)) / w * dur, b = Math.min(w, Math.max(dragFrom, e.offsetX)) / w * dur;
  if (b - a > 0.05) { selection = { a, b }; updateSelInfo(); }
});
wave.addEventListener('pointerup', async (e) => {
  if (dragFrom === null) return;
  const moved = Math.abs(e.offsetX - dragFrom) > 4;
  if (!moved) {   // clique: vai para o ponto
    offset = (e.offsetX / wave.clientWidth) * fileBuffer.duration;
    if (playing) { await ensureAudio(); if (fileSource) { try { fileSource.stop(); } catch {} fileSource.disconnect(); fileSource = null; } play(); }
  }
  dragFrom = null;
});

function renderRegions() {
  regionList.replaceChildren(...regions.map((rg, i) => {
    const li = document.createElement('li');
    const span = document.createElement('span');
    const whole = fileBuffer && rg.start <= 0 && rg.end >= fileBuffer.duration;
    span.innerHTML = `<b>${whole ? 'Música toda' : `${fmtTime(rg.start)} → ${fmtTime(rg.end)}`}</b> · ${describeFx(rg.fx)}`;
    const sel = document.createElement('button'); sel.className = 'btn mini'; sel.textContent = 'Selecionar';
    sel.onclick = () => { selection = { a: rg.start, b: rg.end }; updateSelInfo(); };
    const rem = document.createElement('button'); rem.className = 'btn mini'; rem.textContent = 'Remover';
    rem.onclick = () => { regions.splice(i, 1); pushRegions(); renderRegions(); };
    li.append(span, sel, rem);
    return li;
  }));
}

const PARAM_RANGE = { outputDb: [-24, 24], inputDb: [-24, 24] };
function runCommand(text) {
  if (!text.trim()) return;
  const r = parseCommand(text, !!selection);
  if (!r.understood) { cmdReply.textContent = 'Não entendi. Tente: "adicione um delay", "voz de rádio", "voz de telefone", "voz robótica", "voz grave", "reverb", "mais brilho", "menos S", "mais espaço".'; return; }
  if (r.needsRegion) { cmdReply.textContent = 'Para esse efeito preciso de um trecho: arraste sobre a onda para selecionar, ou escreva os tempos ("de 0:10 até 0:15"), ou "na música toda".'; return; }
  if (r.regionMode) {
    let a, b;
    if (r.hasTime) { a = r.t0; b = r.t1; }
    else if (r.wholeTrack) { a = 0; b = fileBuffer ? fileBuffer.duration : 24 * 3600; }
    else if (selection) { a = selection.a; b = selection.b; }
    if (!(b > a)) { cmdReply.textContent = 'Selecione o trecho primeiro (arraste sobre a onda) ou escreva os tempos no texto.'; return; }
    const where = r.wholeTrack ? 'na música toda' : `no trecho ${fmtTime(a)} → ${fmtTime(b)}`;
    if (r.clear) {
      const before = regions.length;
      regions = regions.filter((rg) => !(rg.start < b && rg.end > a));
      cmdReply.textContent = before === regions.length ? `Não havia efeitos ${where}.` : `Pronto: removi os efeitos ${where}.`;
    } else {
      const same = regions.find((rg) => Math.abs(rg.start - a) < 0.05 && Math.abs(rg.end - b) < 0.05);
      if (same) {
        const fx = same.fx;
        fx.radio = fx.radio || r.fx.radio; fx.phone = fx.phone || r.fx.phone; fx.robot = fx.robot || r.fx.robot;
        if (r.fx.echo > 0) { fx.echo = r.fx.echo; fx.echoDiv = r.fx.echoDiv; }
        if (r.fx.reverb > 0) fx.reverb = r.fx.reverb;
        if (Math.abs(r.fx.pitch) > 0.01) fx.pitch = r.fx.pitch;
      } else {
        if (regions.length >= 32) { cmdReply.textContent = 'Limite de 32 trechos. Remova algum antes.'; return; }
        regions.push({ start: a, end: b, fx: { ...r.fx } });
        regions.sort((x, y) => x.start - y.start);
      }
      cmdReply.textContent = `Pronto: ${r.said.join(', ')} ${where}. Aperte Tocar para ouvir.`;
    }
    pushRegions(); renderRegions();
    return;
  }
  const done = [];
  const apply = (k, v) => {
    const [lo, hi] = PARAM_RANGE[k] || [0, 1];
    const before = settings[k], after = Math.min(hi, Math.max(lo, v));
    settings[k] = after; if (knobs[k]) knobs[k].set(after, false);
    const fmt = (x) => (PARAM_RANGE[k] ? `${x > 0 ? '+' : ''}${x.toFixed(1)} dB` : `${Math.round(x * 100)}%`);
    done.push(Math.abs(after - before) < 1e-4 ? `${k} ${after >= hi ? 'já está no máximo' : after <= lo ? 'já está no mínimo' : 'sem mudança'}` : `${k} ${fmt(before)} → ${fmt(after)}`);
  };
  for (const [k, d] of Object.entries(r.deltas)) apply(k, (settings[k] || 0) + d);
  for (const [k, v] of Object.entries(r.sets)) apply(k, v);
  pushSettings(); save();
  cmdReply.textContent = `Pronto: ${r.said.join(', ')} (${done.join('; ')}).`;
}

document.getElementById('cmdApply').onclick = () => runCommand(cmdInput.value);
cmdInput.addEventListener('keydown', (e) => { if (e.key === 'Enter') runCommand(cmdInput.value); });
[['Delay', 'adicione um delay'], ['Eco curto', 'eco curto'], ['Rádio', 'voz de rádio'], ['Telefone', 'voz de telefone'], ['Reverb', 'reverb de igreja'],
 ['Robô', 'voz robótica'], ['Voz grave', 'voz grave'], ['Voz fina', 'voz fina'], ['Mais brilho', 'mais brilho'], ['Mais espaço', 'mais espaço'],
 ['Menos S', 'menos S'], ['Tirar efeitos', 'tira os efeitos do trecho']].forEach(([label, cmd]) => {
  const b = document.createElement('button'); b.className = 'btn'; b.textContent = label;
  b.onclick = () => { cmdInput.value = cmd; runCommand(cmd); };
  document.getElementById('cmdChips').appendChild(b);
});
updateSelInfo();

// ---------- IA Mix ----------
const aiDialog = document.getElementById('aiDialog'), aiStyle = document.getElementById('aiStyle');
const aiStatus = document.getElementById('aiStatus'), aiList = document.getElementById('aiList'), aiApply = document.getElementById('aiApply');
const aiAll = document.getElementById('aiAll'), aiNone = document.getElementById('aiNone');
STYLES.forEach((st, i) => aiStyle.add(new Option(st.name, i)));
aiStyle.value = 1;
let aiAnalysis = null, aiResult = null;

function updateAiApply() {
  const n = aiResult ? aiResult.items.filter((it) => it.selected).length : 0;
  aiApply.disabled = n === 0;
  aiApply.textContent = `Aplicar selecionadas (${n})`;
}

function renderSuggestions() {
  const els = [];
  for (const t of [...aiResult.notes, 'Ao aplicar, o MAGIC vai para 8 (os valores sugeridos valem exatamente nesse ponto).']) {
    const p = document.createElement('p'); p.className = 'ai-general'; p.textContent = t; els.push(p);
  }
  aiResult.items.forEach((it) => {
    const row = document.createElement('label'); row.className = 'ai-item';
    const cb = document.createElement('input'); cb.type = 'checkbox'; cb.checked = it.selected;
    const head = document.createElement('span');
    const t = document.createElement('span'); t.className = 't'; t.textContent = it.title;
    const v = document.createElement('span'); v.className = 'v'; v.textContent = it.value;
    head.append(t, v);
    const w = document.createElement('span'); w.className = 'w'; w.textContent = it.why;
    cb.onchange = () => { it.selected = cb.checked; row.classList.toggle('off', !cb.checked); updateAiApply(); };
    row.append(cb, head, w);
    els.push(row);
  });
  aiList.replaceChildren(...els);
  aiAll.disabled = aiNone.disabled = false;
  updateAiApply();
}

function showSuggestion() {
  aiResult = aiSuggest(aiAnalysis, +aiStyle.value, fileBuffer.sampleRate);
  renderSuggestions();
  aiStatus.textContent = `Análise pronta (${aiAnalysis.voicedSeconds.toFixed(1)} s de voz). Marque o que quiser e clique em Aplicar selecionadas.`;
}

const setAllAi = (on) => { if (!aiResult) return; aiResult.items.forEach((it) => { it.selected = on; }); renderSuggestions(); };
aiAll.onclick = () => setAllAi(true);
aiNone.onclick = () => setAllAi(false);

document.getElementById('aiBtn').onclick = () => {
  aiStatus.textContent = fileBuffer
    ? `Pronto para analisar "${fileName}" (${fileBuffer.duration.toFixed(1)} s).`
    : 'Grave sua voz (⏺ Gravar) ou abra um áudio, depois clique em Analisar.';
  aiDialog.showModal();
};
document.getElementById('aiClose').onclick = () => aiDialog.close();
aiStyle.onchange = () => { if (aiAnalysis && aiAnalysis.ok) showSuggestion(); };

document.getElementById('aiAnalyse').onclick = () => {
  if (!fileBuffer) { aiStatus.textContent = 'Primeiro grave sua voz (⏺ Gravar) ou abra um áudio (📁).'; return; }
  aiStatus.textContent = 'Ouvindo e analisando a sua voz...';
  aiApply.disabled = true; aiList.replaceChildren();
  setTimeout(() => {   // deixa a mensagem aparecer antes do cálculo
    const ch = fileBuffer.numberOfChannels, len = Math.min(fileBuffer.length, Math.round(fileBuffer.sampleRate * 60));
    const mono = new Float32Array(len);
    for (let c = 0; c < ch; c++) { const d = fileBuffer.getChannelData(c); for (let i = 0; i < len; i++) mono[i] += d[i] / ch; }
    aiAnalysis = aiAnalyse(mono, fileBuffer.sampleRate);
    if (!aiAnalysis.ok) { aiStatus.textContent = 'Não ouvi voz suficiente (preciso de pelo menos 2 segundos cantando). Tente outra gravação.'; return; }
    showSuggestion();
  }, 30);
};

aiApply.onclick = () => {
  const chosen = aiResult.items.filter((it) => it.selected);
  if (!chosen.length) return;
  const values = { magic: 0.8 };
  chosen.forEach((it) => Object.assign(values, it.params));
  for (const [k, v] of Object.entries(values)) {
    settings[k] = v;
    if (knobs[k]) knobs[k].set(v, false);
  }
  keySel.value = settings.tuneKey; delaySel.value = settings.delayDiv;
  pushSettings(); save();
  aiStatus.textContent = `${chosen.length} sugestões aplicadas! Aperte Tocar e compare no BYPASS. Você ainda pode ajustar qualquer knob.`;
};

function encodeWav(buffer) {
  const ch = buffer.numberOfChannels, len = buffer.length, sr = buffer.sampleRate;
  const data = new DataView(new ArrayBuffer(44 + len * ch * 2));
  const str = (o, s) => [...s].forEach((c, i) => data.setUint8(o + i, c.charCodeAt(0)));
  str(0, 'RIFF'); data.setUint32(4, 36 + len * ch * 2, true); str(8, 'WAVE');
  str(12, 'fmt '); data.setUint32(16, 16, true); data.setUint16(20, 1, true); data.setUint16(22, ch, true);
  data.setUint32(24, sr, true); data.setUint32(28, sr * ch * 2, true); data.setUint16(32, ch * 2, true); data.setUint16(34, 16, true);
  str(36, 'data'); data.setUint32(40, len * ch * 2, true);
  const chans = Array.from({ length: ch }, (_, i) => buffer.getChannelData(i));
  let o = 44;
  for (let i = 0; i < len; i++)
    for (let c = 0; c < ch; c++) {
      const v = Math.max(-1, Math.min(1, chans[c][i]));
      data.setInt16(o, v < 0 ? v * 0x8000 : v * 0x7fff, true); o += 2;
    }
  return new Blob([data], { type: 'audio/wav' });
}
