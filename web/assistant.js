// IA MIX (versão web) — porte de Source/VocalAssistant.h.
// Analisa a voz e escolhe os knobs do AURA para chegar na curva-alvo do estilo, explicando cada decisão.

export const BANDS = (() => { const v = []; for (let f = 50; f < 17000; f *= Math.pow(2, 1 / 3)) v.push(f); return v; })();
const NB = BANDS.length;

const TARGETS = [
  [-50.4, -46.4, -21.3, -10.3, -14.8, -19.8, -8.1, -14.2, -10.9, -8.6, -9.1, -11.7, -14.6, -16.7, -18.3, -17.6, -19.7, -19.2, -18.1, -18.2, -17.1, -17.8, -17.3, -17.3, -16.0, -19.6],
  [-55.1, -52.1, -44.4, -37.0, -22.9, -14.5, -10.1, -10.7, -12.4, -7.8, -6.2, -8.1, -13.9, -17.3, -14.5, -17.2, -24.8, -25.1, -27.7, -27.8, -28.8, -22.5, -22.3, -20.2, -21.1, -29.0],
  [-58.4, -56.4, -46.1, -33.6, -21.5, -14.5, -8.0, -8.9, -11.7, -8.1, -9.1, -12.5, -12.4, -14.4, -18.4, -20.7, -22.0, -22.4, -21.5, -21.8, -23.0, -16.2, -14.4, -14.9, -17.0, -20.3],
];
const FIT_FROM_HZ = 125;

// mesmo voicing de Source/VocalChain.h
const V = { hpfMinHz: 40, hpfMaxHz: 160, clarityHz: 2500, clarityQ: 0.8, clarityMaxDb: -6, warmthHz: 400, warmthMaxDb: 6,
  presenceHz: 6500, presenceQ: 0.9, presenceMaxDb: 6, airHz: 8000, airQ: 0.65, airMaxDb: 14 };

export const STYLES = [
  { name: 'Natural (rap / voz falada)', target: 0, tune: 0.00, density: 0.10, reverb: 0.00, delay: 0.03, delayDiv: 2, cleanBias: 0.00, description: 'voz natural, sem afinação, sem efeitos aparentes' },
  { name: 'Trap / Auto-Tune', target: 1, tune: 0.95, density: 0.55, reverb: 0.25, delay: 0.15, delayDiv: 1, cleanBias: 0.00, description: 'autotune forte, voz brilhante, delay de 1/8 e reverb médio' },
  { name: 'Funk', target: 2, tune: 0.80, density: 0.10, reverb: 0.55, delay: 0.08, delayDiv: 2, cleanBias: 0.20, description: 'autotune, corpo nos graves e bastante ambiência' },
  { name: 'Pop / Melódico', target: 1, tune: 0.50, density: 0.40, reverb: 0.25, delay: 0.15, delayDiv: 2, cleanBias: 0.00, description: 'afinação leve, voz clara e brilhante' },
  { name: 'Sertanejo / Pagode / Gospel', target: 0, tune: 0.30, density: 0.35, reverb: 0.30, delay: 0.12, delayDiv: 2, cleanBias: 0.00, description: 'voz quente, afinação suave e reverb de palco' },
  { name: 'Podcast / Fala', target: 0, tune: 0.00, density: 0.20, reverb: 0.00, delay: 0.00, delayDiv: 1, cleanBias: 0.25, description: 'fala limpa e clara, sem efeitos' },
];

export function keyName(key) {
  if (key <= 0) return 'Cromático';
  const n = ['Dó', 'Dó#', 'Ré', 'Ré#', 'Mi', 'Fá', 'Fá#', 'Sol', 'Sol#', 'Lá', 'Lá#', 'Si'];
  return n[((key - 1) / 2) | 0] + ((key - 1) % 2 === 0 ? ' maior' : ' menor');
}

// ---------- biquad (coeficientes + resposta) ----------
function biquad(type, fs, freq, q, gainDb = 0) {
  freq = Math.min(Math.max(freq, 10), fs * 0.45);
  const A = Math.pow(10, gainDb / 40), w = 2 * Math.PI * freq / fs, cw = Math.cos(w), sw = Math.sin(w), al = sw / (2 * q);
  let B0, B1, B2, A0, A1, A2;
  if (type === 'lp') { B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; }
  else if (type === 'hp') { B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; }
  else if (type === 'peak') { B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A; }
  else if (type === 'lowshelf') { const s = 2 * Math.sqrt(A) * al; B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s); A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; }
  else { const s = 2 * Math.sqrt(A) * al; B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s); A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; }
  const c = { b0: B0 / A0, b1: B1 / A0, b2: B2 / A0, a1: A1 / A0, a2: A2 / A0, z1: 0, z2: 0 };
  c.process = (x) => { const y = c.b0 * x + c.z1; c.z1 = c.b1 * x - c.a1 * y + c.z2; c.z2 = c.b2 * x - c.a2 * y; return y; };
  c.magDb = (f) => {
    const w2 = 2 * Math.PI * f / fs, c1 = Math.cos(w2), s1 = Math.sin(w2), c2 = Math.cos(2 * w2), s2 = Math.sin(2 * w2);
    const nr = c.b0 + c.b1 * c1 + c.b2 * c2, ni = -(c.b1 * s1 + c.b2 * s2), dr = 1 + c.a1 * c1 + c.a2 * c2, di = -(c.a1 * s1 + c.a2 * s2);
    return 10 * Math.log10((nr * nr + ni * ni) / (dr * dr + di * di) + 1e-30);
  };
  return c;
}

// ---------- FFT (radix-2) ----------
function fftMag(re) {
  const N = re.length, im = new Float64Array(N);
  for (let i = 1, j = 0; i < N; i++) { let bit = N >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { [re[i], re[j]] = [re[j], re[i]]; } }
  for (let len = 2; len <= N; len <<= 1) {
    const ang = -2 * Math.PI / len, wr = Math.cos(ang), wi = Math.sin(ang);
    for (let i = 0; i < N; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const ar = re[i + k], ai = im[i + k], br = re[i + k + len / 2], bi = im[i + k + len / 2];
        const tr = br * cr - bi * ci, ti = br * ci + bi * cr;
        re[i + k] = ar + tr; im[i + k] = ai + ti; re[i + k + len / 2] = ar - tr; im[i + k + len / 2] = ai - ti;
        const ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr;
      }
    }
  }
  const mag = new Float64Array(N / 2 + 1);
  for (let k = 0; k <= N / 2; k++) mag[k] = Math.hypot(re[k], im[k]);
  return mag;
}

// ---------- análise ----------
export function analyse(x, sr) {
  const a = { ok: false, voicedSeconds: 0, bandDb: new Array(NB).fill(-100), voicedRmsDb: -100, peakDb: -100, spreadDb: 0, noiseGapDb: 0,
    sibilanceDb: -100, rumbleDb: -100, f0Median: 0, tuningDevCents: 0, key: 0, keyConfidence: 0 };
  const hop = Math.round(0.05 * sr);
  if (x.length < hop * 20) return a;
  const lv = []; let pk = 0;
  for (let s = 0; s + hop <= x.length; s += hop) {
    let e = 0; for (let i = 0; i < hop; i++) { const v = x[s + i]; e += v * v; pk = Math.max(pk, Math.abs(v)); }
    lv.push(10 * Math.log10(e / hop + 1e-12));
  }
  const sorted = [...lv].sort((p, q) => p - q);
  const pct = (p) => sorted[Math.min(sorted.length - 1, Math.max(0, Math.floor(p * sorted.length)))];
  const p50 = pct(0.5), p95 = pct(0.95), floorDb = pct(0.03), gate = p50 - 10;
  a.peakDb = 20 * Math.log10(pk + 1e-9); a.spreadDb = p95 - p50;
  let ve = 0, vn = 0; for (const l of lv) if (l > gate) { ve += Math.pow(10, l / 10); vn++; }
  a.voicedRmsDb = vn ? 10 * Math.log10(ve / vn) : -100;
  a.noiseGapDb = a.voicedRmsDb - floorDb;
  a.voicedSeconds = vn * 0.05;
  if (a.voicedSeconds < 2) return a;

  const N = 4096, power = new Float64Array(N / 2 + 1), win = new Float64Array(N);
  for (let i = 0; i < N; i++) win[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / (N - 1));
  for (let s = 0; s + N <= x.length; s += N / 2) {
    let e = 0; for (let i = 0; i < N; i++) e += x[s + i] * x[s + i];
    if (10 * Math.log10(e / N + 1e-12) < gate) continue;
    const re = new Float64Array(N); for (let i = 0; i < N; i++) re[i] = x[s + i] * win[i];
    const mag = fftMag(re);
    for (let k = 1; k <= N / 2; k++) power[k] += mag[k] * mag[k];
  }
  let total = 0, sib = 0, sub = 0, body = 0;
  for (let k = 1; k <= N / 2; k++) {
    const f = k * sr / N, p = power[k]; total += p;
    if (f >= 5000 && f <= 9000) sib += p; if (f >= 40 && f < 80) sub += p; if (f >= 150 && f < 400) body += p;
  }
  a.sibilanceDb = 10 * Math.log10((sib + 1e-20) / (total + 1e-20));
  a.rumbleDb = 10 * Math.log10((sub + 1e-20) / (body + 1e-20));
  BANDS.forEach((fc, b) => {
    const lo = fc / Math.pow(2, 1 / 6), hi = fc * Math.pow(2, 1 / 6); let e = 0;
    for (let k = 1; k <= N / 2; k++) { const f = k * sr / N; if (f >= lo && f < hi) e += power[k]; }
    a.bandDb[b] = 10 * Math.log10((e + 1e-20) / (total + 1e-20));
  });

  // afinação e tom (YIN em ~11 kHz)
  const lp1 = biquad('lp', sr, 1000, 0.54), lp2 = biquad('lp', sr, 1000, 1.31);
  const D = Math.max(1, Math.round(sr / 11025)), dsr = sr / D, y = [];
  for (let i = 0; i < x.length; i++) { const v = lp2.process(lp1.process(x[i])); if (i % D === 0) y.push(v); }
  const W = 512, H = 128, maxTau = Math.floor(dsr / 70), minTau = Math.floor(dsr / 1000), cm = new Float64Array(maxTau + 2);
  const f0s = [], devs = [], pc = new Array(12).fill(0);
  for (let s = 0; s + W <= y.length; s += H) {
    let e = 0; for (let i = 0; i < W; i++) e += y[s + i] * y[s + i];
    if (10 * Math.log10(e / W + 1e-12) < gate - 6) continue;
    let run = 0;
    for (let tau = 1; tau <= maxTau; tau++) { let sum = 0; for (let i = 0; i < W - maxTau; i++) { const v = y[s + i] - y[s + i + tau]; sum += v * v; } run += sum; cm[tau] = sum * tau / (run + 1e-12); }
    let t = -1;
    for (let tau = minTau; tau < maxTau; tau++) if (cm[tau] < 0.12) { while (tau + 1 < maxTau && cm[tau + 1] < cm[tau]) tau++; t = tau; break; }
    if (t < 2) continue;
    const p0 = cm[t - 1], p1 = cm[t], p2 = cm[t + 1], den = p0 - 2 * p1 + p2;
    const f = dsr / (t + (Math.abs(den) > 1e-9 ? Math.max(-1, Math.min(1, 0.5 * (p0 - p2) / den)) : 0));
    const midi = 69 + 12 * Math.log2(f / 440), note = Math.round(midi);
    f0s.push(f); devs.push(Math.abs(midi - note) * 100); pc[((note % 12) + 12) % 12] += 1;
  }
  if (f0s.length > 20) {
    const fs2 = [...f0s].sort((p, q) => p - q); a.f0Median = fs2[fs2.length >> 1];
    a.tuningDevCents = devs.reduce((p, q) => p + q, 0) / devs.length;
    const maj = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88], mnr = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17];
    const corr = (prof, root) => {
      let mx = 0, my = 0; for (let i = 0; i < 12; i++) { mx += pc[i]; my += prof[(i - root + 12) % 12]; } mx /= 12; my /= 12;
      let sxy = 0, sxx = 0, syy = 0; for (let i = 0; i < 12; i++) { const dx = pc[i] - mx, dy = prof[(i - root + 12) % 12] - my; sxy += dx * dy; sxx += dx * dx; syy += dy * dy; }
      return sxy / Math.sqrt(sxx * syy + 1e-12);
    };
    let best = -2, second = -2, bestKey = 0;
    for (let root = 0; root < 12; root++) for (let m = 0; m < 2; m++) {
      const r = corr(m === 0 ? maj : mnr, root);
      if (r > best) { second = best; best = r; bestKey = 1 + root * 2 + m; } else if (r > second) second = r;
    }
    a.keyConfidence = best;
    a.key = (best > 0.7 && best - second > 0.05 && a.voicedSeconds >= 8) ? bestKey : 0;
  }
  a.ok = true;
  return a;
}

const smooth = (x) => x.map((c, b) => 0.25 * x[Math.max(0, b - 1)] + 0.5 * c + 0.25 * x[Math.min(NB - 1, b + 1)]);

function eqResponse(fs, clean, clarity, warmth, presence, air) {
  const hz = V.hpfMinHz + (V.hpfMaxHz - V.hpfMinHz) * clean;
  const fl = [biquad('hp', fs, hz, 0.54), biquad('hp', fs, hz, 1.31), biquad('peak', fs, V.clarityHz, V.clarityQ, V.clarityMaxDb * clarity),
    biquad('lowshelf', fs, V.warmthHz, 0.6, V.warmthMaxDb * warmth), biquad('peak', fs, V.presenceHz, V.presenceQ, V.presenceMaxDb * presence),
    biquad('highshelf', fs, V.airHz, V.airQ, V.airMaxDb * air)];
  return BANDS.map((f) => fl.reduce((s, c) => s + c.magDb(f), 0));
}

// ---------- sugestão ----------
export function suggest(a, styleIndex, fs = 48000) {
  const st = STYLES[Math.max(0, Math.min(STYLES.length - 1, styleIndex))];
  const s = { magic: 0.8, mix: 1, outputDb: 0 }, n = [];
  const why = { input: [], clean: [], warmth: [], clarity: [], presence: [], air: [], deess: [], comp: [], tune: [], space: [] };
  const pct = (x) => `${Math.round(x * 100)}%`, r1 = (x) => x.toFixed(1);
  n.push(`Estilo escolhido: ${st.name} — ${st.description}.`);

  s.inputDb = Math.max(-12, Math.min(12, -20 - a.voicedRmsDb));
  if (Math.abs(s.inputDb) >= 1) why.input.push(`Sua voz chegou com média de ${r1(a.voicedRmsDb)} dB: ajustei a entrada em ${s.inputDb > 0 ? '+' : ''}${r1(s.inputDb)} dB.`);
  if (a.peakDb > -1) n.push(`Atenção: a gravação chegou a ${r1(a.peakDb)} dB de pico; pode ter estourado (clip). Grave um pouco mais baixo.`);

  let clean = 0.25;
  if (a.noiseGapDb < 30) clean = 0.70; else if (a.noiseGapDb < 45) clean = 0.45;
  const rumble = a.rumbleDb > -20;
  if (rumble) clean = Math.max(clean, 0.75);
  clean = Math.min(1, clean + st.cleanBias);
  let capped = false;
  if (a.f0Median > 0) {
    const cap = Math.max(0.1, Math.min(1, (0.6 * a.f0Median - V.hpfMinHz) / (V.hpfMaxHz - V.hpfMinHz)));
    if (clean > cap) { clean = cap; capped = true; }
  }
  s.clean = clean;
  if (a.noiseGapDb < 45) why.clean.push(`O ruído de fundo está só ${Math.round(a.noiseGapDb)} dB abaixo da voz: vale limpar as pausas.`);
  else why.clean.push(`Gravação sem ruído de fundo (${Math.round(a.noiseGapDb)} dB abaixo da voz).`);
  if (rumble) why.clean.push('Tem grave sujo/vento abaixo de 80 Hz: vale subir o corte de graves.');
  if (capped) why.clean.push(`Para não tirar o peso da sua voz (nota média ${Math.round(a.f0Median)} Hz), o corte de graves fica no máximo em ${Math.round(V.hpfMinHz + (V.hpfMaxHz - V.hpfMinHz) * clean)} Hz.`);
  if (!rumble && a.noiseGapDb >= 45) why.clean.push('Só uma limpeza leve.');

  const tgt = smooth(TARGETS[st.target]), inp = smooth(a.bandDb);
  const p = [0.2, 0.3, 0.2, 0.6];
  const cost = (q) => {
    const eq = eqResponse(fs, clean, q[0], q[1], q[2], q[3]);
    const d = []; BANDS.forEach((f, b) => { if (f >= FIT_FROM_HZ) d.push(inp[b] + eq[b] - tgt[b]); });
    const m = d.reduce((x, y) => x + y, 0) / d.length; return d.reduce((x, y) => x + (y - m) * (y - m), 0);
  };
  for (let it = 0; it < 6; it++) for (let k = 0; k < 4; k++) {
    let bestV = p[k], bestC = cost(p);
    for (let step = 0; step <= 20; step++) { p[k] = step * 0.05; const c = cost(p); if (c < bestC - 1e-4) { bestC = c; bestV = p[k]; } }
    p[k] = bestV;
  }
  [s.clarity, s.warmth, s.presence, s.air] = p;

  const diff = inp.map((v, b) => v - tgt[b]);
  const region = (lo, hi) => { let sum = 0, c = 0; BANDS.forEach((f, b) => { if (f >= lo && f < hi) { sum += diff[b]; c++; } }); return c ? sum / c : 0; };
  const rel = (lo, hi) => region(lo, hi) - region(300, 3000);
  const body = rel(100, 300), mud = rel(1500, 3500), pres = rel(5000, 8000), airR = rel(8000, 17000);
  if (body < -2) why.warmth.push(`A voz está fina (falta corpo nos graves): Warmth em ${pct(s.warmth)}.`);
  else if (body > 2) why.warmth.push(`A voz já tem bastante grave: Warmth contido em ${pct(s.warmth)}.`);
  if (mud > 2) why.clarity.push(`Os médios-agudos estão ásperos/anasalados: Clarity em ${pct(s.clarity)} para suavizar.`);
  if (pres < -2) why.presence.push(`Falta presença (a voz fica atrás da batida): Presence em ${pct(s.presence)}.`);
  if (airR < -3) why.air.push(`Falta brilho e "ar" nos agudos: Air em ${pct(s.air)} para o som de estúdio.`);
  else if (airR > 3) why.air.push(`Os agudos já estão brilhantes: Air moderado em ${pct(s.air)}.`);

  const eq = eqResponse(fs, clean, s.clarity, s.warmth, s.presence, s.air);
  let sb = 0, c = 0; BANDS.forEach((f, b) => { if (f >= 5000 && f <= 9000) { sb += eq[b]; c++; } });
  s.deess = Math.max(0.1, Math.min(0.9, 0.15 + (a.sibilanceDb + sb / Math.max(1, c) + 16) * 0.07));
  if (s.deess > 0.5) why.deess.push(`Os "S" e "CH" ficariam agressivos com o brilho: De-Ess em ${pct(s.deess)}.`);

  s.comp = Math.max(0.8, Math.min(1, 0.8 + (a.spreadDb - 5) * 0.05));
  why.comp.push(`O volume da voz varia ${r1(a.spreadDb)} dB entre as partes fortes e médias: compressão em ${pct(s.comp)} (mais o nivelador automático) para ficar constante como em estúdio.`);

  Object.assign(s, { density: st.density, reverb: st.reverb, delay: st.delay, delayDiv: st.delayDiv, tune: st.tune, tuneKey: 0 });
  if (st.tune > 0) {
    if (a.key > 0) { s.tuneKey = a.key; why.tune.push(`Tom detectado na sua voz: ${keyName(a.key)} (confiança ${Math.round(a.keyConfidence * 100)}%). A afinação vai puxar para as notas desse tom. Se a música for em outro tom, troque no seletor do TUNE.`); }
    else why.tune.push('Não deu para identificar o tom com segurança: afinação no modo Cromático (funciona em qualquer música).');
    why.tune.push(`Sua afinação natural desvia em média ${Math.round(a.tuningDevCents)} cents da nota: TUNE em ${pct(s.tune)}.`);
  } else why.tune.push('Estilo sem afinação automática (TUNE desligado).');
  why.space.push(`Estilo ${st.name}: ${st.description}.`);

  const divNames = ['1/4', '1/8', '1/8 D', '1/16'];
  const item = (k, title, value, params) => ({ title, value, params, selected: true, why: why[k].join(' ') || 'Ajuste para chegar no som do estilo escolhido.' });
  const items = [
    item('input', 'Entrada', `${s.inputDb > 0 ? '+' : ''}${r1(s.inputDb)} dB`, { inputDb: s.inputDb }),
    item('clean', 'Limpeza (Clean)', `Clean ${pct(s.clean)}`, { clean: s.clean }),
    item('warmth', 'Corpo (Warmth)', `Warmth ${pct(s.warmth)}`, { warmth: s.warmth }),
    item('clarity', 'Clareza (Clarity)', `Clarity ${pct(s.clarity)}`, { clarity: s.clarity }),
    item('presence', 'Presença (Presence)', `Presence ${pct(s.presence)}`, { presence: s.presence }),
    item('air', 'Brilho (Air)', `Air ${pct(s.air)}`, { air: s.air }),
    item('deess', 'De-Ess', `De-Ess ${pct(s.deess)}`, { deess: s.deess }),
    item('comp', 'Compressão', `Comp ${pct(s.comp)}`, { comp: s.comp }),
    item('tune', 'Afinação (TUNE)', `TUNE ${pct(s.tune)}${s.tune > 0 ? ' · ' + keyName(s.tuneKey) : ''}`, { tune: s.tune, tuneKey: s.tuneKey }),
    item('space', 'Espaço e densidade', `Density ${pct(s.density)} · Reverb ${pct(s.reverb)} · Delay ${pct(s.delay)} (${divNames[s.delayDiv]})`,
      { density: s.density, reverb: s.reverb, delay: s.delay, delayDiv: s.delayDiv }),
  ];
  return { settings: s, notes: n, items };
}
