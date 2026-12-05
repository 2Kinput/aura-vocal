// Comandos de texto em português (porte de Source/CommandParser.h)

export function fmtTime(s) {
  const m = Math.floor(s / 60);
  return `${m}:${(s - m * 60).toFixed(1).padStart(4, '0')}`;
}

function normalise(t) {
  t = t.toLowerCase().normalize('NFD').replace(/[̀-ͯ]/g, '');
  return ' ' + t.replace(/[,;!?()"]/g, ' ') + ' ';
}

const has = (t, words) => words.some((w) => t.includes(w));

function findTimes(t) {
  const s = t.replace(/,/g, '.'), nums = [];
  const re = /(\d+(?:\.\d+)?)(?::(\d+(?:\.\d+)?))?/g;
  let m;
  while ((m = re.exec(s))) {
    const i = m.index, j = i + m[0].length;
    let v = parseFloat(m[1]), clock = false;
    if (m[2] !== undefined) { v = v * 60 + parseFloat(m[2]); clock = true; }
    const after = s.slice(j, j + 10).trimStart();
    const fraction = s[j] === '/' || (i > 0 && s[i - 1] === '/');
    const semis = after.startsWith('semit') || after.startsWith('tom');
    if (!fraction && !semis) nums.push([v, clock || after.startsWith('s') || after.startsWith('seg')]);
  }
  const mentionsSeconds = s.includes('segundo') || s.includes('seg ');
  return nums.filter(([, ok]) => ok || mentionsSeconds).map(([v]) => v).slice(0, 2);
}

// devolve { understood, needsRegion, hasTime, wholeTrack, t0, t1, regionMode, clear, fx, deltas:{}, sets:{}, said:[] }
export function parseCommand(text, hasSelection) {
  const r = { understood: false, needsRegion: false, hasTime: false, wholeTrack: false, t0: 0, t1: 0, regionMode: false, clear: false,
    fx: { radio: false, phone: false, robot: false, echo: 0, echoDiv: 0, reverb: 0, pitch: 0 }, deltas: {}, sets: {}, said: [] };
  const t = normalise(text);

  const times = findTimes(t);
  if (times.length === 2) { r.hasTime = true; r.t0 = Math.min(...times); r.t1 = Math.max(...times); }
  else if (times.length === 1) { r.hasTime = true; r.t0 = times[0]; r.t1 = times[0] + 4; }
  r.wholeTrack = has(t, ['musica toda', 'musica inteira', 'faixa toda', 'faixa inteira', 'o tempo todo', 'tudo']);

  const less = has(t, ['menos', 'diminu', 'abaix', 'reduz', 'tira', 'tire', 'remov', 'sem ']);
  const scale = has(t, ['muito', 'bastante', 'forte', 'bem ']) ? 2 : has(t, ['pouco', 'leve', 'levemente', 'sutil']) ? 0.5 : 1;

  const wRadio = has(t, ['radio', 'am ', 'antig']);
  const wPhone = has(t, ['telefon', 'celular', 'ligacao', 'megafon', 'walkie']);
  const wRobot = has(t, ['robo', 'robot', 'autotune', 'auto-tune', 'auto tune', 't-pain', 'tpain']);
  const wEcho = has(t, ['delay', ' eco ', ' ecos ', ' eco,', ' echo ', 'repeti']);   // " eco " com espaços: "trecho" contém "echo"
  const wRev = has(t, ['reverb', 'reverber', 'igreja', 'hall', 'catedral', 'ambiencia', 'espaco']);
  const ctx = hasSelection || r.hasTime || r.wholeTrack;
  let pitch = 0;
  if (has(t, ['oitava abaixo', 'oitava pra baixo', 'oitava para baixo'])) pitch = -12;
  else if (has(t, ['oitava acima', 'oitava pra cima', 'oitava para cima'])) pitch = 12;
  else if (has(t, ['monstro', 'demoni', 'diabo'])) pitch = -7;
  else if (has(t, ['esquilo', 'chipmunk', 'crianca', 'desenho'])) pitch = 7;
  else if (has(t, ['voz grave', 'voz grossa', 'grosso', 'mais grave']) && ctx) pitch = -4;
  else if (has(t, ['voz fina', 'fininha', 'voz aguda', 'mais fina']) && ctx) pitch = 4;
  const ms = t.match(/([+-]?\d+)\s*semit/);
  if (ms) { pitch = Math.max(-12, Math.min(12, parseInt(ms[1], 10))); if (less && pitch > 0) pitch = -pitch; }

  const regionWords = wRadio || wPhone || wRobot || Math.abs(pitch) > 0.01;
  r.regionMode = ctx || has(t, ['trecho', 'corte', 'parte', 'selecion', 'pedaco']);

  if (r.regionMode && has(t, ['remov', 'tira', 'tire', 'apaga', 'limpa', 'sem efeito', 'desfaz']) && !regionWords && !wEcho && !wRev) {
    r.clear = true; r.understood = true; r.said.push('removi os efeitos do trecho'); return r;
  }

  if (r.regionMode && (regionWords || wEcho || wRev)) {
    const fx = r.fx;
    if (wRadio) { fx.radio = true; r.said.push('voz de rádio'); }
    if (wPhone) { fx.phone = true; r.said.push('voz de telefone'); }
    if (wRobot) { fx.robot = true; r.said.push('voz robótica (autotune no máximo)'); }
    if (Math.abs(pitch) > 0.01) { fx.pitch = pitch; r.said.push(`${pitch < 0 ? 'voz mais grave' : 'voz mais fina'} (${pitch > 0 ? '+' : ''}${pitch} semitons)`); }
    if (wEcho) {
      fx.echo = Math.max(0.2, Math.min(1, 0.6 * scale));
      fx.echoDiv = has(t, ['curto', 'rapido', 'slap']) ? 1 : has(t, ['longo', 'lento']) ? 3 : has(t, ['pontuad', '1/8 d', '1/8d']) ? 2 : t.includes('1/8') ? 1 : 0;
      r.said.push(`eco/delay de ${['1/4', '1/8', '1/8 pontuado', '1/2'][fx.echoDiv]}${scale > 1 ? ' forte' : scale < 1 ? ' leve' : ''}`);
    }
    if (wRev) { fx.reverb = Math.max(0.2, Math.min(1, 0.6 * scale)); r.said.push(`reverb${scale > 1 ? ' grande' : scale < 1 ? ' leve' : ''}`); }
    r.understood = true; return r;
  }
  if (regionWords) { r.understood = true; r.needsRegion = true; return r; }

  // ajustes da voz inteira
  const step = 0.15 * scale, dir = less ? -1 : 1;
  const delta = (id, sign, what) => { r.deltas[id] = (r.deltas[id] || 0) + sign * step; r.said.push(what); };
  if (has(t, ['brilh', 'agud', ' ar ', 'aberta', 'clara'])) delta('air', dir, less ? 'menos brilho' : 'mais brilho');
  if (has(t, ['grave', 'corpo', 'peso', 'encorpad', 'gorda'])) delta('warmth', dir, less ? 'menos grave/corpo' : 'mais corpo nos graves');
  if (has(t, ['presenc', 'frente', 'na cara', 'destac'])) delta('presence', dir, less ? 'menos presença' : 'mais presença');
  if (has(t, [' s ', 'sibil', 'chiad', 'esse', 'sss'])) { r.deltas.deess = (less ? 1 : -1) * step; r.said.push(less ? 'menos "S" (mais De-Ess)' : 'mais "S" (menos De-Ess)'); }
  if (has(t, ['abafad', 'embolad', 'nasal', 'anasalad'])) { r.deltas.clarity = step; r.said.push('menos som abafado/anasalado (mais Clarity)'); }
  if (has(t, ['seca', 'seco', 'sem reverb', 'sem efeito'])) { r.sets.reverb = 0; r.sets.delay = 0; r.said.push('voz seca (sem reverb e delay)'); }
  else {
    if (wRev) delta('reverb', dir, less ? 'menos reverb/espaço' : 'mais reverb/espaço');
    if (wEcho) delta('delay', dir, less ? 'menos delay' : 'mais delay');
  }
  if (has(t, ['afinad', 'afinacao'])) delta('tune', dir, less ? 'menos afinação automática' : 'mais afinação automática');
  if (has(t, ['natural']) && !has(t, ['mais', 'aument', 'sobe', 'suba', 'coloc', 'adicion', 'bota', 'poe', 'quero', 'add'])) { r.sets.tune = 0; r.said.push('afinação desligada (voz natural)'); }
  if (has(t, ['comprim', 'constante', 'compress', 'control'])) delta('comp', dir, less ? 'menos compressão' : 'mais compressão');
  if (has(t, ['satur', 'sujo', 'suja', 'quente', 'densa', 'grunge', 'distorc'])) delta('density', dir, less ? 'menos saturação' : 'mais saturação/densidade');
  if (has(t, ['ruido', 'barulho', 'chiado de fundo', 'limp'])) delta('clean', 1, 'mais limpeza de ruído');
  if (has(t, ['volume', 'mais alto', 'mais alta', 'mais baixo', 'mais baixa'])) {
    const down = has(t, ['baix', 'menos']);
    r.deltas.outputDb = (down ? -2 : 2) * scale; r.said.push(down ? 'volume mais baixo' : 'volume mais alto');
  }
  r.understood = r.said.length > 0;
  return r;
}

export function describeFx(fx) {
  const p = [];
  if (fx.radio) p.push('Rádio');
  if (fx.phone) p.push('Telefone');
  if (fx.robot) p.push('Robô');
  if (Math.abs(fx.pitch || 0) > 0.01) p.push(`Tom ${fx.pitch > 0 ? '+' : ''}${fx.pitch}`);
  if (fx.echo > 0) p.push(`Eco ${['1/4', '1/8', '1/8 D', '1/2'][fx.echoDiv || 0]}`);
  if (fx.reverb > 0) p.push('Reverb');
  return p.join(', ');
}
