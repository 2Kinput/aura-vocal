#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include "Biquad.h"
#include "PitchCorrector.h"
#include "RegionFx.h"

// Valores de controle já lidos dos parâmetros (0..1 para "quantidades").
struct ChainSettings
{
    float inputDb  = 0.0f;
    float magic    = 0.7f;
    float tune     = 0.0f;   // afinação automática (0 = desligada)
    int   tuneKey  = 0;      // 0 = cromático; 1..24 = C maior, C menor, C# maior...
    float clean    = 0.5f;
    float deess    = 0.4f;
    float clarity  = 0.4f;
    float warmth   = 0.3f;
    float presence = 0.5f;
    float air      = 0.4f;
    float comp     = 0.5f;
    float density  = 0.3f;
    float reverb   = 0.25f;
    float delay    = 0.15f;
    int   delayDiv = 2;      // 0 = 1/4, 1 = 1/8, 2 = 1/8 pontuada, 3 = 1/16
    float outputDb = 0.0f;
    float mix      = 1.0f;
    bool  bypass   = false;
    double bpm     = 120.0;
    double timeSec = 0.0;    // posição da música no início do bloco (para os efeitos por trecho)
    bool  hasTime  = false;  // a DAW está informando a posição (tocando)
};

// Constantes de "voicing" (o caráter do processador). Os valores padrão foram
// calibrados por Tests/LiftMatch.cpp contra gravações de referência antes/depois.
struct Voicing
{
    // CLEAN
    float hpfMinHz = 40.0f, hpfMaxHz = 160.0f;
    float gateBaseDb = -62.0f, gateSpanDb = 22.0f, gateRangeDb = 18.0f;
    float deessDetectHz = 6500.0f, deessSplitHz = 4500.0f, deessThrBaseDb = -14.0f, deessThrSpanDb = 22.0f;
    // Nivelador automático (escala com o MAGIC)
    float levelTargetDb = -17.0f, levelMaxGainDb = 20.0f;
    // TONE
    float clarityHz = 2500.0f, clarityQ = 0.8f, clarityMaxDb = -6.0f;
    float warmthHz = 400.0f, warmthMaxDb = 6.0f;
    float presenceHz = 6500.0f, presenceQ = 0.9f, presenceMaxDb = 6.0f;
    float airHz = 8000.0f, airQ = 0.65f, airMaxDb = 14.0f;
    // MAGIC: no 8 a cadeia fica exatamente como calibrada; no 10 vai 25% além
    float magicScale = 1.25f;
    // CONTROL
    float compThrBaseDb = -8.0f, compThrSpanDb = 24.0f, compRatioSpan = 4.5f, makeupScale = 0.45f;
    // SPACE
    float reverbWetMax = 1.0f, delayWetMax = 1.0f, delayFeedback = 0.45f;
    float reverbRoom = 0.80f, reverbWidth = 0.20f, delayWidth = 0.25f;   // largura 0 = centro (mono), 1 = estéreo total
    // MASTER: ganho final no limitador (escala com o MAGIC) e teto de pico
    float masterDriveDb = 4.0f;
    float ceilingDb = -0.3f;
};

// Cadeia vocal: Entrada -> Clean -> Tone -> Control -> Space -> Master -> Saída
class VocalChain
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, const ChainSettings& s);

    Voicing voicing;
    RegionList regions;      // efeitos por trecho (copiados pelo processador antes de cada bloco)
    void voicingChanged() { lastClean = lastClarity = lastWarmth = lastPresence = lastAir = -1.0f; prepareFixedFilters(); }

    // Medidores lidos pela interface (thread-safe)
    std::atomic<float> inputPeak  { 0.0f };   // linear
    std::atomic<float> outputPeak { 0.0f };   // linear
    std::atomic<float> reductionDb { 0.0f };  // redução de ganho total (positivo)

private:
    void updateFilters (const ChainSettings& eff);
    void prepareFixedFilters();
    float coef (float ms) const;
    float readDelay (int ch, float delaySamples) const;

    double fs = 44100.0;

    // CLEAN
    Biquad hpfA, hpfB;          // corte de graves sujos
    Biquad deessHP, deessBP;    // de-esser (banda alta + detector)
    float gateEnv = 0.0f, gateGainDb = 0.0f;
    float deessEnv = 0.0f, deessGrDb = 0.0f;
    float levelEnv = 0.0f, levelGainDb = 0.0f;

    // TUNE
    PitchCorrector tuner;

    // efeitos por trecho
    RegionProcessor regionFx;

    // TONE
    Biquad clarityCut, warmShelf, presencePeak, airShelf;

    // CONTROL
    float compEnv = 0.0f;

    // SPACE
    juce::Reverb reverb;
    Biquad reverbSendHP, delayHP, delayLP;
    juce::AudioBuffer<float> reverbBuffer, dryBuffer, delayBuffer;
    int delayWritePos = 0;
    float delayTimeSmoothed = 0.0f;

    // MASTER
    float limiterGain = 1.0f;

    juce::SmoothedValue<float> inGain, outGain, mixAmt, bypassAmt, reverbWet, delayWet;

    // cache para evitar recalcular coeficientes a cada bloco
    float lastClean = -1, lastClarity = -1, lastWarmth = -1, lastPresence = -1, lastAir = -1;
};
