# AURA Vocal

Processador vocal de um knob: uma cadeia de mixagem de voz completa, controlada pelo knob **MAGIC**.
Formatos: VST3 e Standalone (Windows). Feito em C++ com JUCE.

## Cadeia de sinal

Entrada → **CLEAN** → **TONE** → **CONTROL** → **SPACE** → **MASTER** → Saída

| Bloco   | Knob     | O que faz |
|---------|----------|-----------|
| —       | MAGIC    | Escala a cadeia inteira de uma vez: 0 = voz crua, 10 = tratamento completo |
| CLEAN   | Clean    | Passa-altas de 4ª ordem (40–160 Hz) + expansor que reduz o ruído entre frases |
| CLEAN   | De-Ess   | De-esser em banda dividida (detecta 6,5 kHz, atenua acima de 4,5 kHz) |
| TUNE    | Tune + Tom | Afinação automática (YIN + deslocador de pitch). Pouco = natural, máximo = efeito robótico. Tom: cromático ou qualquer tom maior/menor |
| TONE    | Clarity  | Corte em 350 Hz (som embolado) + leve realce em 2,2 kHz |
| TONE    | Warmth   | Shelf de graves em 180 Hz |
| TONE    | Presence | Realce em 4,5 kHz |
| TONE    | Air      | Shelf de agudos em 11 kHz |
| CONTROL | Comp     | Compressor com joelho suave e ganho de compensação automático |
| CONTROL | Density  | Saturação suave (tanh) |
| SPACE   | Reverb   | Reverb com o envio filtrado (sem graves) |
| SPACE   | Delay    | Delay ping-pong sincronizado ao BPM (1/4, 1/8, 1/8 D, 1/16) |
| MASTER  | Input / Output / Mix | Ganho de entrada, volume final e mistura com o sinal original; limitador de pico em −0,5 dBFS |

Extras: 25 presets por estilo, VU de redução de ganho, medidores IN/OUT e BYPASS.

## Comando de texto e efeitos por trecho

Botão **TEXTO** no plugin e caixa de comando na web. Escreva o que quer, em português:

- **Num trecho** (efeito só naquele pedaço): "adicione um delay", "eco curto", "voz de rádio", "voz de telefone",
  "voz robótica", "voz grave", "voz de monstro", "voz fina", "+3 semitons", "reverb de igreja", "tira os efeitos do trecho".
- **Na voz inteira** (sem trecho): "mais brilho", "menos grave", "mais presença", "menos S", "mais espaço",
  "deixa a voz mais seca", "mais afinado", "mais alto".
- **Como marcar o trecho:** no plugin (Cubase, FL, REAPER...), dê play e use **Marcar início / Marcar fim**, ou
  escreva os tempos no texto ("voz de rádio de 0:10 até 0:15", "dos 20 aos 24 segundos", "na música toda").
  O plugin não consegue ler a seleção da linha do tempo da DAW; ele acompanha a posição da música e aplica o
  efeito sempre que ela passa pelo trecho. Os trechos ficam salvos no projeto. Na web, arraste sobre a forma de onda.
- O eco/delay de um trecho continua repetindo depois que o trecho acaba (como um "throw" de produtor).
- Código: `Source/CommandParser.h`, `Source/RegionFx.h`, `Source/TextFxPanel.h`, `web/commands.js`; teste: `Tests/CommandTest.cpp`.

## IA MIX (produtor automático)

Botão **IA MIX** no plugin (funciona dentro do Cubase, FL Studio, REAPER etc.) e **✨ IA Mix** na web.
A IA escuta ~12 s da voz, analisa e ajusta todos os knobs, explicando cada decisão:

- **Análise:** equilíbrio de graves/médios/agudos (1/3 de oitava), nível, variação de volume, ruído de fundo,
  grave sujo abaixo de 80 Hz, sibilância, nota média da voz, desvio de afinação e **tom da música**
  (perfis de Krumhansl-Kessler; só escolhe o tom com confiança alta, senão usa Cromático).
- **Decisão:** busca os valores de Clarity/Warmth/Presence/Air que levam a voz até a curva-alvo do estilo
  (curvas medidas em vozes finalizadas de referência), regra de produtor para o corte de graves
  (nunca acima de ~60% da nota da voz), De-Ess pela sibilância prevista, compressão pela dinâmica,
  e afinação/espaço pelo estilo (Natural, Trap/Auto-Tune, Funk, Pop, Sertanejo/Pagode/Gospel, Podcast).
- Roda 100% no computador, sem internet. Código: `Source/VocalAssistant.h` e `web/assistant.js`;
  teste: `Tests/AssistTest.cpp`.

## Versão web

Pasta `web/` (publicada em https://aura-vocal-weld.vercel.app): a mesma cadeia rodando num AudioWorklet.
- **⏺ Gravar**: grava a voz pelo microfone; depois é só tocar com o AURA, comparar no BYPASS e exportar.
- **🎙 Ao vivo**: processa o microfone em tempo real (use fones).
- **📁 Abrir áudio** e **⬇ Exportar WAV**: trata um arquivo e baixa o resultado.

## Calibração

`Tests/LiftDeep.cpp` compara versões alinhadas no tempo (curva de EQ, compressão, afinação, ecos, reverb, estéreo),
`Tests/HostRender.cpp` processa arquivos pelo VST3 instalado (como uma DAW) e
`Tests/LiftAnalyze.cpp` mede a diferença entre gravações de referência antes/depois (espectro, volume, dinâmica,
ruído, estéreo, sibilância) e `Tests/LiftMatch.cpp` ajusta knobs e constantes de voicing do AURA para chegar ao mesmo
resultado. As constantes calibradas ficam em `Voicing` (`Source/VocalChain.h`) e em `V` (`web/aura-worklet.js`).

## Compilar (Windows)

Requisitos: Visual Studio 2026 com C++ e Windows SDK, CMake ≥ 3.22, JUCE em `../.tools/JUCE`.

```bash
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

Saídas:
- `build/AuraVocal_artefacts/Release/VST3/AURA Vocal.vst3` → copie para `C:\Program Files\Common Files\VST3`
- `build/AuraVocal_artefacts/Release/Standalone/AURA Vocal.exe`

## Licença do JUCE

O JUCE tem licença dupla (AGPLv3 ou comercial). Para vender o plugin com código fechado, é preciso uma licença comercial do JUCE.
AU (Mac) precisa ser compilado num Mac; AAX precisa do SDK e da assinatura da Avid.
