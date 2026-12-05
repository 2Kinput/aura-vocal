// AURA Vocal — cadeia vocal em AudioWorklet (porte direto de Source/VocalChain.cpp)

const toDb = (g) => 20 * Math.log10(g + 1e-9);
const fromDb = (db) => Math.pow(10, db * 0.05);

class Biquad {
  constructor() { this.b0 = 1; this.b1 = 0; this.b2 = 0; this.a1 = 0; this.a2 = 0; this.z1 = [0, 0]; this.z2 = [0, 0]; }
  set(type, fs, freq, q, gainDb = 0) {
    freq = Math.min(Math.max(freq, 10), fs * 0.45);
    const A = Math.pow(10, gainDb / 40);
    const w = 2 * Math.PI * freq / fs, cw = Math.cos(w), sw = Math.sin(w), alpha = sw / (2 * q);
    let B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
    switch (type) {
      case 'lp': B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
      case 'hp': B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
      case 'bp': B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
      case 'peak': B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
      case 'lowshelf': {
        const s = 2 * Math.sqrt(A) * alpha;
        B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
        A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; break;
      }
      case 'highshelf': {
        const s = 2 * Math.sqrt(A) * alpha;
        B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
        A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; break;
      }
    }
    this.b0 = B0 / A0; this.b1 = B1 / A0; this.b2 = B2 / A0; this.a1 = A1 / A0; this.a2 = A2 / A0;
  }
  process(x, ch) {
    const y = this.b0 * x + this.z1[ch];
    this.z1[ch] = this.b1 * x - this.a1 * y + this.z2[ch];
    this.z2[ch] = this.b2 * x - this.a2 * y;
    return y;
  }
  reset() { this.z1 = [0, 0]; this.z2 = [0, 0]; }
}

class Smoothed {
  constructor(fs, seconds, v = 0) { this.steps = Math.round(fs * seconds); this.cur = v; this.target = v; this.left = 0; this.inc = 0; }
  setTarget(v) { if (v === this.target) return; this.target = v; this.left = this.steps; this.inc = (v - this.cur) / this.steps; }
  next() { if (this.left > 0) { this.cur += this.inc; if (--this.left === 0) this.cur = this.target; } return this.cur; }
}

// Reverb estilo Freeverb (mesmo algoritmo do juce::Reverb)
class Freeverb {
  constructor(fs) {
    const scale = fs / 44100, spread = 23;
    const combT = [1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617], apT = [556, 441, 341, 225];
    this.combs = [0, 1].map((ch) => combT.map((t) => ({ buf: new Float32Array(Math.round((t + ch * spread) * scale)), i: 0, last: 0 })));
    this.aps = [0, 1].map((ch) => apT.map((t) => ({ buf: new Float32Array(Math.round((t + ch * spread) * scale)), i: 0 })));
    const room = V.reverbRoom, damping = 0.45, width = V.reverbWidth, wet = 1 * 3;
    this.feedback = room * 0.28 + 0.7;
    this.damp = damping * 0.4;
    this.wet1 = 0.5 * wet * (1 + width);
    this.wet2 = 0.5 * wet * (1 - width);
    this.gain = 0.015;
  }
  processStereo(L, R, n) {
    for (let i = 0; i < n; i++) {
      const input = (L[i] + R[i]) * this.gain;
      const out = [0, 0];
      for (let ch = 0; ch < 2; ch++) {
        let o = 0;
        for (const c of this.combs[ch]) {
          const y = c.buf[c.i];
          c.last = y * (1 - this.damp) + c.last * this.damp;
          c.buf[c.i] = input + c.last * this.feedback;
          if (++c.i >= c.buf.length) c.i = 0;
          o += y;
        }
        for (const a of this.aps[ch]) {
          const b = a.buf[a.i];
          a.buf[a.i] = o + b * 0.5;
          if (++a.i >= a.buf.length) a.i = 0;
          o = b - o;
        }
        out[ch] = o;
      }
      L[i] = out[0] * this.wet1 + out[1] * this.wet2;
      R[i] = out[1] * this.wet1 + out[0] * this.wet2;
    }
  }
}

const BEATS = [1, 0.5, 0.75, 0.25];

// Afinação automática (porte de Source/PitchCorrector.h)
class PitchCorrector {
  constructor(fs) {
    this.fs = fs;
    this.decim = Math.max(1, Math.round(fs / 11025)); this.dfs = fs / this.decim;
    this.lp1 = new Biquad(); this.lp2 = new Biquad();
    this.lp1.set('lp', fs, 1000, 0.54); this.lp2.set('lp', fs, 1000, 1.31);
    this.detSize = 1024; this.detWin = 512; this.hop = 64;
    this.det = new Float32Array(this.detSize); this.w = new Float32Array(this.detWin); this.d = new Float32Array(this.detWin / 2 + 2);
    this.winLen = Math.round(0.040 * fs);
    this.lineSize = 1; while (this.lineSize < this.winLen * 2 + 8) this.lineSize <<= 1;
    this.line = [new Float32Array(this.lineSize), new Float32Array(this.lineSize)];
    this.detPos = 0; this.decimCount = 0; this.hopCount = 0; this.writePos = 0;
    this.phase = 0; this.curSemis = 0; this.targetSemis = 0; this.smooth = 0.001; this.ratio = 1;
    this.amount = 0; this.key = 0; this.shift = 0; this.alwaysOn = false;
    this.lock = 1; this.lockCoef = 1 - Math.exp(-1 / (0.03 * fs));
  }
  setParams(amount, key) { this.amount = Math.min(1, Math.max(0, amount)); this.key = key | 0; }
  setShift(semis) { this.shift = Math.max(-12, Math.min(12, semis)); }
  setAlwaysOn(on) { this.alwaysOn = on; }
  active() { return this.amount > 0.001 || Math.abs(this.shift) > 0.01 || this.alwaysOn; }
  read(ch, delay) {
    let rp = this.writePos - delay; while (rp < 0) rp += this.lineSize;
    const i0 = rp | 0, fr = rp - i0, L = this.line[ch], m = this.lineSize - 1;
    const a = L[i0 & m], b = L[(i0 + 1) & m];
    return a + fr * (b - a);
  }
  nearest(midi) {
    if (this.key <= 0) return Math.round(midi);
    const major = [0, 2, 4, 5, 7, 9, 11], minor = [0, 2, 3, 5, 7, 8, 10];
    const root = ((this.key - 1) / 2) | 0, scale = (this.key - 1) % 2 === 0 ? major : minor;
    let best = Math.round(midi), dist = 1e9;
    const base = Math.floor(midi) - 2;
    for (let n = base; n <= base + 5; n++) {
      const pc = (((n - root) % 12) + 12) % 12;
      if (scale.includes(pc) && Math.abs(n - midi) < dist) { dist = Math.abs(n - midi); best = n; }
    }
    return best;
  }
  analyse() {
    const W = this.detWin, w = this.w, d = this.d;
    let energy = 0;
    for (let i = 0; i < W; i++) { const v = this.det[(this.detPos - W + i + this.detSize) & (this.detSize - 1)]; w[i] = v; energy += v * v; }
    let f0 = 0;
    if (10 * Math.log10(energy / W + 1e-12) > -55) {
      const minTau = (this.dfs / 1000) | 0, maxTau = Math.min(W / 2, (this.dfs / 70) | 0);
      let run = 0, found = -1;
      for (let tau = 1; tau <= maxTau; tau++) {
        let s = 0; for (let i = 0; i < W - maxTau; i++) { const v = w[i] - w[i + tau]; s += v * v; }
        run += s; d[tau] = s * tau / (run + 1e-12);
      }
      for (let tau = minTau; tau < maxTau; tau++) if (d[tau] < 0.15) { while (tau + 1 < maxTau && d[tau + 1] < d[tau]) tau++; found = tau; break; }
      if (found > 1) {
        const a = d[found - 1], b = d[found], c = d[found + 1], den = a - 2 * b + c;
        const shift = Math.abs(den) > 1e-9 ? Math.max(-1, Math.min(1, 0.5 * (a - c) / den)) : 0;
        f0 = this.dfs / (found + shift);
      }
    }
    if (f0 > 0 && this.amount > 0.001) {
      const midi = 69 + 12 * Math.log2(f0 / 440);
      this.targetSemis = this.nearest(midi) - midi + this.shift;
      const tau = 0.4 * Math.pow(1 - this.amount, 2.5) + 0.001;
      this.smooth = 1 - Math.exp(-1 / (tau * this.fs));
    } else {
      this.targetSemis = this.shift; this.smooth = 1 - Math.exp(-1 / ((Math.abs(this.shift) > 0.01 ? 0.02 : 0.08) * this.fs));
    }
  }
  process(x) {   // x = [L, R], alterado no lugar
    const f = this.lp2.process(this.lp1.process(0.5 * (x[0] + x[1]), 0), 0);
    if (++this.decimCount >= this.decim) {
      this.decimCount = 0;
      this.det[this.detPos] = f; this.detPos = (this.detPos + 1) & (this.detSize - 1);
      if (++this.hopCount >= this.hop) { this.hopCount = 0; this.analyse(); }
    }
    this.curSemis += (this.targetSemis - this.curSemis) * this.smooth;
    this.ratio = Math.pow(2, this.curSemis / 12);
    this.line[0][this.writePos] = x[0]; this.line[1][this.writePos] = x[1];
    this.phase += (1 - this.ratio) / this.winLen;
    this.phase -= Math.floor(this.phase);
    // sem correção: cruza o ganho para uma leitura só (mudar ganho não muda a afinação; mudar o atraso mudaria)
    this.lock += ((Math.abs(this.ratio - 1) < 2e-4 ? 1 : 0) - this.lock) * this.lockCoef;
    const p2 = this.phase + 0.5 - Math.floor(this.phase + 0.5);
    let g1 = 0.5 - 0.5 * Math.cos(2 * Math.PI * this.phase), g2 = 1 - g1;
    const keep1 = g1 >= g2 ? 1 : 0;
    g1 += this.lock * (keep1 - g1); g2 += this.lock * ((1 - keep1) - g2);
    for (let ch = 0; ch < 2; ch++) x[ch] = g1 * this.read(ch, 1 + this.phase * this.winLen) + g2 * this.read(ch, 1 + p2 * this.winLen);
    this.writePos = (this.writePos + 1) & (this.lineSize - 1);
  }
}


// Efeitos por trecho (porte de Source/RegionFx.h)
class RegionProcessor {
  constructor(fs) {
    this.fs = fs;
    const mk = (t, f, q, g) => { const b = new Biquad(); b.set(t, fs, f, q, g || 0); return b; };
    this.rHP = [mk('hp', 450, 0.707), mk('hp', 450, 0.707)]; this.rLP = [mk('lp', 3000, 0.707), mk('lp', 3000, 0.707), mk('lp', 3000, 0.707)];
    this.rMid = mk('peak', 1500, 0.8, 5);
    this.pHP = [mk('hp', 700, 0.9), mk('hp', 700, 0.9)]; this.pLP = [mk('lp', 2600, 0.9), mk('lp', 2600, 0.9), mk('lp', 2600, 0.9)];
    this.echoHP = mk('hp', 250, 0.707); this.echoLP = mk('lp', 5000, 0.707);
    this.echoLine = new Float32Array(Math.round(fs * 2.5) + 4); this.echoPos = 0; this.echoDiv = 0;
    this.slew = 1 - Math.exp(-1 / (0.020 * fs));
    this.radioE = 0; this.phoneE = 0; this.robotE = 0; this.echoE = 0; this.reverbE = 0; this.pitchE = 0;
  }
  update(list, t, hasTime) {
    let radio = false, phone = false, robot = false, echo = 0, echoDiv = 0, reverb = 0, pitch = 0;
    if (hasTime) for (const rg of list) {
      if (t >= rg.start && t < rg.end) {
        const fx = rg.fx;
        radio = radio || !!fx.radio; phone = phone || !!fx.phone; robot = robot || !!fx.robot;
        if ((fx.echo || 0) > echo) { echo = fx.echo; echoDiv = fx.echoDiv || 0; }
        reverb = Math.max(reverb, fx.reverb || 0);
        if (Math.abs(fx.pitch || 0) > Math.abs(pitch)) pitch = fx.pitch;
      }
    }
    if (echo > 0) this.echoDiv = echoDiv;
    const k = this.slew;
    this.radioE += ((radio ? 1 : 0) - this.radioE) * k; this.phoneE += ((phone ? 1 : 0) - this.phoneE) * k;
    this.robotE += ((robot ? 1 : 0) - this.robotE) * k; this.echoE += (echo - this.echoE) * k;
    this.reverbE += (reverb - this.reverbE) * k; this.pitchE += (pitch - this.pitchE) * k;
  }
  colour(x) {
    if (this.radioE > 0.001) for (let ch = 0; ch < 2; ch++) {
      let v = this.rHP[1].process(this.rHP[0].process(x[ch], ch), ch);
      v = Math.tanh(v * 2) * 0.7;
      v = this.rMid.process(this.rLP[2].process(this.rLP[1].process(this.rLP[0].process(v, ch), ch), ch), ch);
      x[ch] += this.radioE * (v - x[ch]);
    }
    if (this.phoneE > 0.001) {
      let v = this.pHP[1].process(this.pHP[0].process(0.5 * (x[0] + x[1]), 0), 0);
      v = Math.tanh(v * 6) * 0.45;
      v = this.pLP[2].process(this.pLP[1].process(this.pLP[0].process(v, 0), 0), 0);
      for (let ch = 0; ch < 2; ch++) x[ch] += this.phoneE * (v - x[ch]);
    }
  }
  echo(x, bpm) {
    const beats = [1, 0.5, 0.75, 2], size = this.echoLine.length;
    const d = Math.min(size - 4, 60 / Math.min(300, Math.max(30, bpm)) * beats[Math.min(3, Math.max(0, this.echoDiv))] * this.fs);
    let rp = this.echoPos - d; while (rp < 0) rp += size;
    const i0 = rp | 0, fr = rp - i0, L = this.echoLine;
    const delayed = L[i0] + fr * (L[(i0 + 1) % size] - L[i0]);
    const fb = this.echoLP.process(this.echoHP.process(delayed, 0), 0);
    L[this.echoPos] = 0.5 * (x[0] + x[1]) * this.echoE + 0.5 * fb;
    this.echoPos = (this.echoPos + 1) % size;
    x[0] += delayed * 0.9; x[1] += delayed * 0.9;
  }
}

// Mesmas constantes de "voicing" de Source/VocalChain.h (calibradas por Tests/LiftMatch.cpp)
const V = {
  hpfMinHz: 40, hpfMaxHz: 160,
  gateBaseDb: -62, gateSpanDb: 22, gateRangeDb: 18,
  deessDetectHz: 6500, deessSplitHz: 4500, deessThrBaseDb: -14, deessThrSpanDb: 22,
  levelTargetDb: -17, levelMaxGainDb: 20,
  clarityHz: 2500, clarityQ: 0.8, clarityMaxDb: -6,
  warmthHz: 400, warmthMaxDb: 6,
  presenceHz: 6500, presenceQ: 0.9, presenceMaxDb: 6,
  airHz: 8000, airQ: 0.65, airMaxDb: 14,
  magicScale: 1.25,
  compThrBaseDb: -8, compThrSpanDb: 24, compRatioSpan: 4.5, makeupScale: 0.45,
  reverbWetMax: 1.0, delayWetMax: 1.0, delayFeedback: 0.45,
  reverbRoom: 0.80, reverbWidth: 0.20, delayWidth: 0.25,
  masterDriveDb: 4, ceilingDb: -0.3,
};

class AuraProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    this.fs = sampleRate;
    this.s = Object.assign({
      inputDb: 0, magic: 0.7, clean: 0.5, deess: 0.4, clarity: 0.4, warmth: 0.3, presence: 0.5, air: 0.4,
      comp: 0.5, density: 0.3, reverb: 0.25, delay: 0.15, delayDiv: 2, outputDb: 0, mix: 1, bypass: false, bpm: 120,
    }, (options.processorOptions || {}).settings || {});

    const fs = this.fs;
    this.hpfA = new Biquad(); this.hpfB = new Biquad();
    this.deessHP = new Biquad(); this.deessBP = new Biquad();
    this.clarityCut = new Biquad(); this.warmShelf = new Biquad();
    this.presencePeak = new Biquad(); this.airShelf = new Biquad();
    this.reverbSendHP = new Biquad(); this.delayHP = new Biquad(); this.delayLP = new Biquad();
    this.reverbSendHP.set('hp', fs, 250, 0.707);
    this.delayHP.set('hp', fs, 300, 0.707);
    this.delayLP.set('lp', fs, 4500, 0.707);
    this.deessHP.set('hp', fs, V.deessSplitHz, 0.707);
    this.deessBP.set('bp', fs, V.deessDetectHz, 1.2);
    this.levelEnv = 0; this.levelGainDb = 0;
    this.tuner = new PitchCorrector(fs);
    this.regionFx = new RegionProcessor(fs);
    const po = options.processorOptions || {};
    this.regions = po.regions || [];
    this.offlineTimeline = !!po.offlineTimeline;   // exportação: tempo = quadro atual
    this.play = { playing: false, startedAt: 0, offset: 0, duration: 0 };

    this.reverb = new Freeverb(fs);
    this.delayBuf = [new Float32Array(Math.round(2.5 * fs) + 4), new Float32Array(Math.round(2.5 * fs) + 4)];
    this.delayPos = 0; this.delayTime = 0;
    this.gateEnv = 0; this.gateGainDb = 0; this.deessEnv = 0; this.deessGrDb = 0; this.compEnv = 0; this.limGain = 1;

    this.inGain = new Smoothed(fs, 0.05, fromDb(this.s.inputDb));
    this.outGain = new Smoothed(fs, 0.05, fromDb(this.s.outputDb));
    this.mixAmt = new Smoothed(fs, 0.05, this.s.mix);
    this.bypassAmt = new Smoothed(fs, 0.05, this.s.bypass ? 1 : 0);
    this.reverbWet = new Smoothed(fs, 0.05, 0);
    this.delayWet = new Smoothed(fs, 0.05, 0);

    this.last = {};
    this.meterIn = 0; this.meterOut = 0; this.meterGr = 0; this.meterCount = 0;
    this.allocated = 0;

    this.port.onmessage = (e) => {
      const d = e.data || {};
      if (d.settings) Object.assign(this.s, d.settings);
      if (d.regions) this.regions = d.regions;
      if (d.play) this.play = d.play;
    };
  }

  coef(ms) { return Math.exp(-1 / (0.001 * ms * this.fs)); }

  ensure(n) {
    if (n <= this.allocated) return;
    this.dry = [new Float32Array(n), new Float32Array(n)];
    this.rev = [new Float32Array(n), new Float32Array(n)];
    this.allocated = n;
  }

  updateFilters(e) {
    const fs = this.fs, L = this.last;
    if (e.clean !== L.clean) { const hz = V.hpfMinHz + (V.hpfMaxHz - V.hpfMinHz) * e.clean; this.hpfA.set('hp', fs, hz, 0.54); this.hpfB.set('hp', fs, hz, 1.31); L.clean = e.clean; }
    if (e.clarity !== L.clarity) { this.clarityCut.set('peak', fs, V.clarityHz, V.clarityQ, V.clarityMaxDb * e.clarity); L.clarity = e.clarity; }
    if (e.warmth !== L.warmth) { this.warmShelf.set('lowshelf', fs, V.warmthHz, 0.6, V.warmthMaxDb * e.warmth); L.warmth = e.warmth; }
    if (e.presence !== L.presence) { this.presencePeak.set('peak', fs, V.presenceHz, V.presenceQ, V.presenceMaxDb * e.presence); L.presence = e.presence; }
    if (e.air !== L.air) { this.airShelf.set('highshelf', fs, V.airHz, V.airQ, V.airMaxDb * e.air); L.air = e.air; }
  }

  readDelay(ch, d) {
    const buf = this.delayBuf[ch], size = buf.length;
    let rp = this.delayPos - d;
    while (rp < 0) rp += size;
    const i0 = Math.floor(rp), i1 = (i0 + 1) % size, f = rp - i0;
    return buf[i0] + f * (buf[i1] - buf[i0]);
  }

  process(inputs, outputs) {
    const input = inputs[0], output = outputs[0];
    if (!output || output.length === 0) return true;
    const n = output[0].length;
    this.ensure(n);

    // entrada mono vira estéreo
    const inL = input && input[0] ? input[0] : null;
    const inR = input && input[1] ? input[1] : inL;
    const outL = output[0], outR = output[1] || output[0];
    for (let i = 0; i < n; i++) {
      this.dry[0][i] = inL ? inL[i] : 0;
      this.dry[1][i] = inR ? inR[i] : 0;
    }

    const s = this.s, m = s.magic * V.magicScale;
    const e = {
      clean: s.clean * m, deess: s.deess * m, clarity: s.clarity * m, warmth: s.warmth * m, presence: s.presence * m,
      air: s.air * m, comp: s.comp * m, density: s.density * m, reverb: s.reverb * m, delay: s.delay * m,
    };
    this.updateFilters(e);
    this.tuner.setParams(Math.min(1, (s.tune || 0) * m), s.tuneKey || 0);
    const needsTuner = this.regions.some((r) => r.fx && (r.fx.robot || Math.abs(r.fx.pitch || 0) > 0.01));
    this.tuner.setAlwaysOn(needsTuner);
    const tuneOn = this.tuner.active();
    const anyRegions = this.regions.length > 0;
    let t0 = 0, hasTime = false;
    if (this.offlineTimeline) { t0 = currentFrame / sampleRate; hasTime = true; }
    else if (this.play.playing && this.play.duration > 0) { t0 = (currentTime - this.play.startedAt + this.play.offset) % this.play.duration; hasTime = true; }

    this.inGain.setTarget(fromDb(s.inputDb));
    this.outGain.setTarget(fromDb(s.outputDb));
    this.mixAmt.setTarget(s.mix);
    this.bypassAmt.setTarget(s.bypass ? 1 : 0);
    this.reverbWet.setTarget(V.reverbWetMax * e.reverb);
    this.delayWet.setTarget(V.delayWetMax * e.delay);

    const levelAmt = Math.min(1, m);
    const driveGain = fromDb(V.masterDriveDb * Math.min(1, m));
    const gateThr = V.gateBaseDb + V.gateSpanDb * e.clean;
    const gateRange = V.gateRangeDb * Math.min(1, e.clean * 2);
    const deessThr = V.deessThrBaseDb - V.deessThrSpanDb * e.deess;
    const compThr = V.compThrBaseDb - V.compThrSpanDb * e.comp;
    const compRatio = 1.5 + V.compRatioSpan * e.comp;
    const knee = 8;
    const makeup = -compThr * (1 - 1 / compRatio) * V.makeupScale * Math.min(1, e.comp * 3);
    const drive = 1 + 4 * e.density;
    const ceiling = fromDb(V.ceilingDb);
    const lvlAvg = this.coef(300), lvlSlew = this.coef(250);

    const gAtk = this.coef(1), gRel = this.coef(120), gOpen = this.coef(2), gClose = this.coef(80);
    const dAtk = this.coef(0.5), dRel = this.coef(60), cAtk = this.coef(5), cRel = this.coef(100);
    const limRel = this.coef(60), slew = this.coef(80);

    const bpm = Math.min(300, Math.max(30, s.bpm || 120));
    const size = this.delayBuf[0].length;
    const delayTarget = Math.min(size - 4, 60 / bpm * BEATS[Math.min(3, Math.max(0, s.delayDiv | 0))] * this.fs);
    if (this.delayTime <= 0) this.delayTime = delayTarget;

    let inPk = 0, outPk = 0, maxGr = 0;
    const x = [0, 0], hi = [0, 0], delayed = [0, 0];
    const work = [outL, outR];

    for (let i = 0; i < n; i++) {
      const ig = this.inGain.next();
      for (let ch = 0; ch < 2; ch++) { x[ch] = this.dry[ch][i] * ig; inPk = Math.max(inPk, Math.abs(x[ch])); }

      // CLEAN: corte de graves
      for (let ch = 0; ch < 2; ch++) x[ch] = this.hpfB.process(this.hpfA.process(x[ch], ch), ch);

      // Nivelador automático
      {
        const pk = Math.max(Math.abs(x[0]), Math.abs(x[1]));
        this.levelEnv = pk * pk + lvlAvg * (this.levelEnv - pk * pk);
        const envDb = 10 * Math.log10(this.levelEnv + 1e-12);
        if (envDb > -50) {
          const t = Math.min(V.levelMaxGainDb, Math.max(-6, V.levelTargetDb - 3 - envDb)) * levelAmt;
          this.levelGainDb = t + lvlSlew * (this.levelGainDb - t);
        }
        const g = fromDb(this.levelGainDb);
        x[0] *= g; x[1] *= g;
      }

      // CLEAN: expansor
      const lvl = Math.max(Math.abs(x[0]), Math.abs(x[1]));
      this.gateEnv = lvl > this.gateEnv ? lvl + gAtk * (this.gateEnv - lvl) : lvl + gRel * (this.gateEnv - lvl);
      {
        const envDb = toDb(this.gateEnv);
        const t = envDb < gateThr ? Math.max((envDb - gateThr) * 1.5, -gateRange) : 0;
        this.gateGainDb = t > this.gateGainDb ? t + gOpen * (this.gateGainDb - t) : t + gClose * (this.gateGainDb - t);
        const g = fromDb(this.gateGainDb);
        x[0] *= g; x[1] *= g;
      }

      // TUNE: afinação automática
      if (anyRegions) this.regionFx.update(this.regions, t0 + i / sampleRate, hasTime);
      if (tuneOn) {
        if (anyRegions) { this.tuner.setParams(Math.max(Math.min(1, (s.tune || 0) * m), this.regionFx.robotE), s.tuneKey || 0); this.tuner.setShift(this.regionFx.pitchE); }
        this.tuner.process(x);
      }

      // CLEAN: de-esser
      {
        hi[0] = this.deessHP.process(x[0], 0); hi[1] = this.deessHP.process(x[1], 1);
        const side = Math.abs(this.deessBP.process((x[0] + x[1]) * 0.5, 0));
        this.deessEnv = side > this.deessEnv ? side + dAtk * (this.deessEnv - side) : side + dRel * (this.deessEnv - side);
        let gr = 0;
        if (e.deess > 0.001) { const over = toDb(this.deessEnv) - deessThr; gr = over > 0 ? Math.min(over * 0.75, 12) : 0; }
        this.deessGrDb = gr > this.deessGrDb ? gr : gr + dRel * (this.deessGrDb - gr);
        const g = fromDb(-this.deessGrDb);
        x[0] -= hi[0] * (1 - g); x[1] -= hi[1] * (1 - g);
      }

      // TONE
      for (let ch = 0; ch < 2; ch++) {
        let v = this.clarityCut.process(x[ch], ch);
        v = this.warmShelf.process(v, ch);
        v = this.presencePeak.process(v, ch);
        x[ch] = this.airShelf.process(v, ch);
      }

      // CONTROL: compressor
      let compGr = 0;
      {
        const pk = Math.max(Math.abs(x[0]), Math.abs(x[1]));
        this.compEnv = pk > this.compEnv ? pk + cAtk * (this.compEnv - pk) : pk + cRel * (this.compEnv - pk);
        if (e.comp > 0.001) {
          const over = toDb(this.compEnv) - compThr, slope = 1 / compRatio - 1;
          let grDb;
          if (2 * over < -knee) grDb = 0;
          else if (2 * Math.abs(over) <= knee) { const t = over + knee * 0.5; grDb = slope * t * t / (2 * knee); }
          else grDb = slope * over;
          compGr = -grDb;
          const g = fromDb(grDb + makeup);
          x[0] *= g; x[1] *= g;
        }
      }

      // CONTROL: densidade
      if (e.density > 0.001) {
        const norm = 1 / drive;
        for (let ch = 0; ch < 2; ch++) { const sat = Math.tanh(x[ch] * drive) * norm; x[ch] += e.density * (sat - x[ch]); }
      }
      maxGr = Math.max(maxGr, compGr + this.deessGrDb);
      if (anyRegions) this.regionFx.colour(x);

      // SPACE
      this.delayTime = delayTarget + slew * (this.delayTime - delayTarget);
      const rw = this.reverbWet.next(), dw = this.delayWet.next();
      delayed[0] = this.readDelay(0, this.delayTime);
      delayed[1] = this.readDelay(1, this.delayTime);
      const dMid = 0.5 * (delayed[0] + delayed[1]);
      const dOut0 = dMid + V.delayWidth * (delayed[0] - dMid), dOut1 = dMid + V.delayWidth * (delayed[1] - dMid);
      for (let ch = 0; ch < 2; ch++) {
        this.rev[ch][i] = this.reverbSendHP.process(x[ch], ch) * (rw + (anyRegions ? this.regionFx.reverbE * 0.9 : 0));
        const fb = this.delayLP.process(this.delayHP.process(delayed[1 - ch], ch), ch);
        this.delayBuf[ch][this.delayPos] = (ch === 0 ? x[ch] : 0) + V.delayFeedback * fb;
        work[ch][i] = x[ch] + (ch === 0 ? dOut0 : dOut1) * dw;
      }
      if (anyRegions) {
        const y = [work[0][i], work[1][i]];
        this.regionFx.echo(y, bpm);
        work[0][i] = y[0]; work[1][i] = y[1];
      }
      this.delayPos = (this.delayPos + 1) % size;
    }

    this.reverb.processStereo(this.rev[0], this.rev[1], n);

    // MASTER
    for (let i = 0; i < n; i++) {
      const mx = this.mixAmt.next(), og = this.outGain.next(), bp = this.bypassAmt.next();
      const y0 = (this.dry[0][i] * (1 - mx) + (work[0][i] + this.rev[0][i]) * mx * driveGain) * og;
      const y1 = (this.dry[1][i] * (1 - mx) + (work[1][i] + this.rev[1][i]) * mx * driveGain) * og;
      const pk = Math.max(Math.abs(y0), Math.abs(y1));
      if (pk * this.limGain > ceiling) this.limGain = ceiling / pk;
      else this.limGain = 1 + limRel * (this.limGain - 1);
      const w0 = Math.max(-ceiling, Math.min(ceiling, y0 * this.limGain));
      const w1 = Math.max(-ceiling, Math.min(ceiling, y1 * this.limGain));
      const o0 = w0 * (1 - bp) + this.dry[0][i] * bp;
      const o1 = w1 * (1 - bp) + this.dry[1][i] * bp;
      outL[i] = o0;
      if (outR !== outL) outR[i] = o1;
      outPk = Math.max(outPk, Math.abs(o0), Math.abs(o1));
    }

    // medidores (~30 Hz)
    this.meterIn = Math.max(this.meterIn, inPk);
    this.meterOut = Math.max(this.meterOut, outPk);
    this.meterGr = Math.max(this.meterGr, s.bypass ? 0 : maxGr);
    this.meterCount += n;
    if (this.meterCount >= this.fs / 30) {
      this.port.postMessage({ meters: { in: this.meterIn, out: this.meterOut, gr: this.meterGr } });
      this.meterIn = this.meterOut = this.meterGr = 0; this.meterCount = 0;
    }
    return true;
  }
}

registerProcessor('aura-vocal', AuraProcessor);

// Gravador: captura o microfone cru em blocos e envia para a página
class AuraRecorder extends AudioWorkletProcessor {
  constructor() { super(); this.buf = new Float32Array(4096); this.n = 0; this.on = true;
    this.port.onmessage = (e) => { if (e.data === 'flush') { this.flush(); this.port.postMessage('done'); } }; }
  flush() { if (this.n > 0) { this.port.postMessage(this.buf.slice(0, this.n)); this.n = 0; } }
  process(inputs) {
    const inp = inputs[0];
    if (inp && inp[0]) {
      const L = inp[0], R = inp[1] || inp[0];
      for (let i = 0; i < L.length; i++) {
        this.buf[this.n++] = 0.5 * (L[i] + R[i]);
        if (this.n === this.buf.length) this.flush();
      }
    }
    return true;
  }
}
registerProcessor('aura-recorder', AuraRecorder);
